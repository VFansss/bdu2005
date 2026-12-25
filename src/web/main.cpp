// The game in a web page. The page (web/app.js) owns the player's disc image, input and sound; this program
// asks it for pieces of the disc and hands it sound. The picture goes to #canvas with WebGL 2.
// Threads and context set up as in hell2k's src/host/main.cpp.
#include "bomb_seed.hpp"
#include "frame_rate.hpp"
#include "player_name.hpp"
#include "session.hpp"
#include "version.hpp"

#include "ge_gl.hpp"

#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#pragma clang diagnostic ignored "-Wdollar-in-identifier-extension"  // $0: the arguments of EM_ASM

namespace {

constexpr int kWidth = 480;
constexpr int kHeight = 272;
constexpr double kVblankMs = 1001.0 / 60.0;  // 59.94 Hz

struct Game {
    std::unique_ptr<bomb2k5::Session> session;
    std::unique_ptr<pspweb::GeGl> renderer;  // belongs to the graphics thread
    std::atomic<bool> drawing{false};        // the renderer is ready
    std::atomic<int> wanted_scale{1};
    std::atomic<int> waiting{0};             // pictures queued and not drawn yet
    bomb2k5::RateGovernor governor;
    bomb2k5::RateMode rate = bomb2k5::RateMode::kAutomatic;
    double due = 0;                          // when the next vblank should start
    double last_tick = 0;
    int bombs = 0;                           // those the page knows about
    double graphics_ms = 0;
    double waited_ms = 0;
    bool asking_name = false;                // the page is showing the window for the name
    std::string name;                        // written so far
    bomb2k5::Pad pad;                         // the last input from the page
    std::vector<std::uint8_t> picture;       // drawn in software; empty with WebGL
};
Game g;

void start_renderer(bool threaded) {
    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
    attributes.majorVersion = 2;
    attributes.alpha = attributes.depth = attributes.stencil = attributes.antialias = false;
    attributes.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
    if (threaded) attributes.proxyContextToMainThread = EMSCRIPTEN_WEBGL_CONTEXT_PROXY_DISALLOW;
    const auto context = emscripten_webgl_create_context("#canvas", &attributes);
    auto renderer = std::make_unique<pspweb::GeGl>(g.session->runtime().memory());
    if (context <= 0 || emscripten_webgl_make_context_current(context) != EMSCRIPTEN_RESULT_SUCCESS || !renderer->init()) {
        MAIN_THREAD_ASYNC_EM_ASM({ Module.onGameStopped("WebGL 2 does not start in this browser. Try ?video=software."); });
        return;
    }
    g.renderer = std::move(renderer);
    g.session->kernel().ge().set_gl(g.renderer.get());
    g.drawing = true;
}

void show_picture() {
    auto& kernel = g.session->kernel();
    auto& worker = kernel.ge_worker();
    if (!g.picture.empty()) {
        kernel.read_framebuffer(g.picture.data());
        EM_ASM({ Module.onPicture(HEAPU8.subarray($0, $0 + $1)); }, g.picture.data(), g.picture.size());
        return;
    }
    if (g.waiting.load() > 1) return;  // the graphics thread is behind: do not make it later
    ++g.waiting;
    const auto& d = kernel.display();
    worker.post([&worker, fb = d.framebuffer, stride = d.stride, format = d.format] {
        --g.waiting;
        if (!g.drawing) return;
        const int scale = std::clamp(g.wanted_scale.load(), 1, g.renderer->max_render_scale());
        int width = 0;
        int height = 0;
        emscripten_get_canvas_element_size("#canvas", &width, &height);
        if (scale != g.renderer->render_scale() || width != kWidth * scale) {
            const int used = g.renderer->set_render_scale(scale);
            emscripten_set_canvas_element_size("#canvas", kWidth * used, kHeight * used);
        }
        const int used = g.renderer->render_scale();
        g.renderer->present(fb, stride, format, 0, kWidth * used, kHeight * used);
        worker.mark_presented();
    });
}

/// `pause_ms`: how long the browser took to call again, when that is too long, or 0. A slow graphics card shows
/// only there: WebGL calls return at once and are drawn later.
bool run_vblank(double pause_ms) {
    auto& kernel = g.session->kernel();
    const double began = emscripten_get_now();
    bomb2k5::Pad pad = g.pad;
    g.session->read_finger(pad);
    g.session->set_pad(pad);
    const bool alive = g.session->frame(bomb2k5::kFrameBudgetMs);
    const double all = emscripten_get_now() - began;
    if (g.picture.empty())
        kernel.ge_worker().post([] { if (g.drawing) g.renderer->next_frame(); });

    const double waited = kernel.ge_wait_ms();
    const double graphics = kernel.ge_worker().busy_ms();
    const double processor = all - (waited - g.waited_ms);
    const double busy = kernel.ge_worker().threaded() ? std::max(processor, graphics - g.graphics_ms) : all;
    EM_ASM({ Module.onVblank($0, $1, $2, $3); }, processor, graphics - g.graphics_ms, static_cast<int>(kernel.display().flips), g.governor.rate());
    if (bomb2k5::bombs_started() != g.bombs) {
        g.bombs = bomb2k5::bombs_started();
        EM_ASM({ Module.onBomb($0 >>> 0); }, *bomb2k5::bomb_seed());
    }
    const auto request = bomb2k5::name_request();
    if (request && !g.asking_name)
        EM_ASM({ Module.onNameRequest(UTF8ToString($0), $1); }, request->text.c_str(), static_cast<int>(request->limit));
    g.asking_name = request.has_value();
    g.waited_ms = waited;
    g.graphics_ms = graphics;
    g.governor.enter(g.session->minigame());
    bomb2k5::set_game_rate(g.session->runtime().memory(), g.governor.update(g.rate, std::max(busy, pause_ms), kernel.display().flips));
    return alive;
}

// Called at the rate of the monitor. One vblank at most half a frame early, a second one only when more than
// half a frame late: a 60 Hz monitor gets one per picture, not zero and two by turns because of jitter.
void tick() {
    const double now = emscripten_get_now();
    const double pause = now - g.last_tick > kVblankMs * 1.5 ? now - g.last_tick : 0;
    g.last_tick = now;
    if (now - g.due > 100.0) g.due = now;  // hidden page or a long pause: do not catch up
    int done = 0;
    while (done < 2 && now - g.due >= (done == 0 ? -kVblankMs / 2 : kVblankMs / 2)) {
        g.due += kVblankMs;
        ++done;
        std::string why;
        try {
            if (run_vblank(pause)) continue;
            why = g.session->kernel().halt_reason();
        } catch (const std::exception& e) {  // otherwise the page would stand still without a word
            why = e.what();
        }
        emscripten_cancel_main_loop();
        EM_ASM({ Module.onGameStopped(UTF8ToString($0)); }, why.c_str());
        return;
    }
    if (done > 0) show_picture();
}

}  // namespace

extern "C" {

/// The page has written BOOT.BIN and the list of files. `seed`: of every bomb; negative for a new one each time.
/// Returns 0 when the game cannot start.
EMSCRIPTEN_KEEPALIVE int bomb_start(int webgl, int threaded, int debug, int jit, int skip_intro, double seed) {
    std::optional<std::uint32_t> fixed;
    if (seed >= 0) fixed = static_cast<std::uint32_t>(seed);
    try {
        g.session = std::make_unique<bomb2k5::Session>(bomb2k5::Session::Config{
            .disc = "/disc", .memstick = "/bomb2k5/ms0", .debug_memstick = "/bomb2k5/ms0_debug", .debug = debug != 0, .jit = jit != 0, .seed = fixed, .skip_intro = skip_intro != 0, .manifest = "/disc.manifest"});
    } catch (const std::exception& e) {
        EM_ASM({ Module.onGameStopped(UTF8ToString($0)); }, e.what());
        return 0;
    }
    bomb2k5::let_player_type(true);
    auto& kernel = g.session->kernel();
    if (webgl == 0) g.picture.resize(static_cast<std::size_t>(kWidth) * kHeight * 4);
    else if (threaded != 0) kernel.ge_worker().start([] { start_renderer(true); }, "#canvas");
    else start_renderer(false);
    kernel.set_audio_sink([](const std::int16_t* samples, std::uint32_t frames) {
        EM_ASM({ Module.onSound(HEAP16.subarray($0 >> 1, ($0 >> 1) + $1 * 2)); }, samples, frames);
    });
    g.due = g.last_tick = emscripten_get_now();
    emscripten_set_main_loop(tick, 0, false);
    return 1;
}

/// The finger or the mouse is on the picture when `finger` is not 0, in pixels of 480x272.
EMSCRIPTEN_KEEPALIVE void bomb_pad(int buttons, int x, int y, int finger, double finger_x, double finger_y) {
    g.pad = {.buttons = static_cast<std::uint32_t>(buttons), .x = static_cast<std::uint8_t>(x), .y = static_cast<std::uint8_t>(y), .finger = finger != 0,
             .finger_x = static_cast<float>(finger_x), .finger_y = static_cast<float>(finger_y)};
}

EMSCRIPTEN_KEEPALIVE void bomb_scale(int scale) { g.wanted_scale = scale; }

/// 30, 60, or anything else for automatic.
EMSCRIPTEN_KEEPALIVE void bomb_rate(int rate) {
    g.rate = rate == 60 ? bomb2k5::RateMode::k60 : rate == 30 ? bomb2k5::RateMode::k30 : bomb2k5::RateMode::kAutomatic;
}

EMSCRIPTEN_KEEPALIVE void bomb_skip_module() {
    if (g.session) g.session->skip_module();
}

/// The name of the minigame being played, empty for none: config/controls.json has its buttons.
EMSCRIPTEN_KEEPALIVE const char* bomb_minigame() {
    const auto name = g.session ? g.session->minigame() : std::string_view{};
    return name.empty() ? "" : name.data();  // constants
}

/// The stick that the finger is moving on the picture, in pixels of 480x272: its middle (0, 1) and the knob (2, 3). -1000: none.
EMSCRIPTEN_KEEPALIVE double bomb_finger_stick(int what) {
    const auto stick = g.session ? g.session->finger_stick() : std::nullopt;
    if (!stick) return -1000;
    return what == 0 ? stick->x : what == 1 ? stick->y : what == 2 ? stick->knob_x : stick->knob_y;
}

/// The answer to Module.onNameRequest: its letters one by one, then the end.
EMSCRIPTEN_KEEPALIVE void bomb_name_letter(int letter) {
    if (letter > 0 && letter < 0x80) g.name += static_cast<char>(letter);
}
EMSCRIPTEN_KEEPALIVE void bomb_name_done(int cancelled) {
    bomb2k5::answer_name(cancelled != 0 ? std::nullopt : std::optional(g.name));
    g.name.clear();
}

/// From now until the page is reloaded.
EMSCRIPTEN_KEEPALIVE void bomb_debug() {
    if (g.session) g.session->enable_debug();
}

EMSCRIPTEN_KEEPALIVE void bomb_jit(int on) {
    if (g.session) g.session->set_jit(on != 0);
}

}  // extern "C"

int main() {
    const std::string version(bomb2k5::version());
    EM_ASM({ Module.onProgramReady(UTF8ToString($0)); }, version.c_str());
    return 0;
}
