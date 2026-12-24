// The game in a window: SDL3 for the window, input and sound, OpenGL for the picture.
#include "audio.hpp"
#include "cheats.hpp"
#include "frame_rate.hpp"
#include "input_script.hpp"
#include "player_files.hpp"
#include "remote.hpp"
#include "screen.hpp"
#include "session.hpp"
#include "system_movie_decoder.hpp"
#include "version.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <string>

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr int kWidth = 480;
constexpr int kHeight = 272;
constexpr std::chrono::nanoseconds kVblank{16'683'333};  // 59.94 Hz, whatever the monitor does

fs::path from_utf8(const char* text) { return fs::path(reinterpret_cast<const char8_t*>(text)); }

std::string to_utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

struct Options {
    fs::path disc;       // extracted disc; empty: the player's own copy
    fs::path data;       // saves and the imported disc; empty: the usual folder of the system
    fs::path iso;
    fs::path dump;       // prefix of test pictures
    int dump_every = 0;
    int frames = 0;      // 0: until the player leaves
    bdu2005::Screen::Options screen;
    bdu2005::RateMode rate = bdu2005::RateMode::kAutomatic;
    bool cheats = false; // F10 defuses the module on screen
    bool fast = false;   // tests: do not wait for the clock
    bdu2005::InputScript script;
    fs::path remote;     // file with commands, see remote.hpp
};

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        if (flag == "--hidden") { o.screen.hidden = true; continue; }
        if (flag == "--software") { o.screen.software = true; continue; }
        if (flag == "--cheats") { o.cheats = true; continue; }
        if (flag == "--fast") { o.fast = true; continue; }
        if (flag[0] != '-') { o.iso = from_utf8(argv[i]); continue; }  // a file dropped on the program
        if (++i >= argc) return false;
        const char* value = argv[i];
        if (flag == "--disc") o.disc = from_utf8(value);
        else if (flag == "--data") o.data = from_utf8(value);
        else if (flag == "--dump") o.dump = from_utf8(value);
        else if (flag == "--dump-every") o.dump_every = std::atoi(value);
        else if (flag == "--frames") o.frames = std::atoi(value);
        else if (flag == "--fps") {
            const std::string rate = value;
            if (rate == "30") o.rate = bdu2005::RateMode::k30;
            else if (rate == "60") o.rate = bdu2005::RateMode::k60;
            else if (rate != "auto") return false;
        }
        else if (flag == "--scale") o.screen.scale = std::atoi(value);
        else if (flag == "--threads") o.screen.threads = std::atoi(value) != 0;
        else if (flag == "--remote") o.remote = from_utf8(value);
        else if (flag == "--press") { if (!o.script.add(value)) return false; }
        else return false;
    }
    return true;
}

bool g_silent = false;  // tests: nobody is there to close a message

void show_error(SDL_Window* window, const std::string& text) {
    std::cerr << "[app] " << text << std::endl;
    if (!g_silent)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "bdu2005", text.c_str(), window);
}

// ---- input ------------------------------------------------------------------------------------

struct KeyBinding { SDL_Scancode key; std::uint32_t button; };
constexpr KeyBinding kKeys[] = {
    {SDL_SCANCODE_UP, pspweb::pad::kUp},          {SDL_SCANCODE_DOWN, pspweb::pad::kDown},
    {SDL_SCANCODE_LEFT, pspweb::pad::kLeft},      {SDL_SCANCODE_RIGHT, pspweb::pad::kRight},
    {SDL_SCANCODE_Z, pspweb::pad::kCross},        {SDL_SCANCODE_X, pspweb::pad::kCircle},
    {SDL_SCANCODE_A, pspweb::pad::kSquare},       {SDL_SCANCODE_S, pspweb::pad::kTriangle},
    {SDL_SCANCODE_Q, pspweb::pad::kL},            {SDL_SCANCODE_W, pspweb::pad::kR},
    {SDL_SCANCODE_RETURN, pspweb::pad::kStart},   {SDL_SCANCODE_BACKSPACE, pspweb::pad::kSelect},
};
struct PadBinding { SDL_GamepadButton from; std::uint32_t button; };
constexpr PadBinding kPadButtons[] = {
    {SDL_GAMEPAD_BUTTON_DPAD_UP, pspweb::pad::kUp},       {SDL_GAMEPAD_BUTTON_DPAD_DOWN, pspweb::pad::kDown},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, pspweb::pad::kLeft},   {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, pspweb::pad::kRight},
    {SDL_GAMEPAD_BUTTON_SOUTH, pspweb::pad::kCross},      {SDL_GAMEPAD_BUTTON_EAST, pspweb::pad::kCircle},
    {SDL_GAMEPAD_BUTTON_WEST, pspweb::pad::kSquare},      {SDL_GAMEPAD_BUTTON_NORTH, pspweb::pad::kTriangle},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, pspweb::pad::kL},  {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, pspweb::pad::kR},
    {SDL_GAMEPAD_BUTTON_START, pspweb::pad::kStart},      {SDL_GAMEPAD_BUTTON_BACK, pspweb::pad::kSelect},
};

bdu2005::Pad read_input(SDL_Gamepad* gamepad) {
    bdu2005::Pad pad;
    const bool* keys = SDL_GetKeyboardState(nullptr);
    if ((SDL_GetModState() & SDL_KMOD_ALT) == 0)
        for (const auto& k : kKeys)
            if (keys[k.key]) pad.buttons |= k.button;
    int x = 0;
    int y = 0;
    if (gamepad != nullptr) {
        for (const auto& b : kPadButtons)
            if (SDL_GetGamepadButton(gamepad, b.from)) pad.buttons |= b.button;
        x = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX) / 256;
        y = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY) / 256;
    }
    if (keys[SDL_SCANCODE_J]) x = -127;  // I J K L: the stick
    if (keys[SDL_SCANCODE_L]) x = 127;
    if (keys[SDL_SCANCODE_I]) y = -127;
    if (keys[SDL_SCANCODE_K]) y = 127;
    pad.x = static_cast<std::uint8_t>(std::clamp(x + 128, 0, 255));
    pad.y = static_cast<std::uint8_t>(std::clamp(y + 128, 0, 255));
    return pad;
}

// ---- the player's copy of the game --------------------------------------------------------------

/// Waits for the player to drop or choose an ISO. False when they close the window.
bool ask_for_iso(SDL_Window* window, const fs::path& disc) {
    static std::string chosen;  // written by the dialog, which may answer from another thread
    static std::atomic<bool> answered{false};
    const auto open_dialog = [&] {
        static const SDL_DialogFileFilter filter{"PSP disc image", "iso"};
        SDL_ShowOpenFileDialog(
            [](void*, const char* const* files, int) {
                if (files != nullptr && *files != nullptr) chosen = *files;
                answered = true;
            },
            nullptr, window, &filter, 1, nullptr, false);
    };
    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    std::string message = "Drop the ISO here, or press Enter to choose it.";
    bool ready = false;
    for (bool open = true; open && !ready;) {
        SDL_Event event;
        std::string file;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) open = false;
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE) open = false;
            if ((event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_RETURN && !event.key.repeat) ||
                event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                open_dialog();
            if (event.type == SDL_EVENT_DROP_FILE) file = event.drop.data;
        }
        if (answered.exchange(false)) file = chosen;
        const auto draw = [&](const std::string& text) {
            SDL_SetRenderDrawColor(renderer, 16, 18, 24, 255);
            SDL_RenderClear(renderer);
            SDL_SetRenderScale(renderer, 2, 2);
            SDL_SetRenderDrawColor(renderer, 230, 230, 235, 255);
            SDL_RenderDebugText(renderer, 16, 24, "bdu2005 needs your own copy of the game:");
            SDL_RenderDebugText(renderer, 16, 40, "Smart Bomb for PSP, USA edition (ULUS-10016).");
            SDL_SetRenderDrawColor(renderer, 255, 120, 90, 255);
            for (std::size_t at = 0, line = 0; at < text.size(); ++line) {  // lines of at most 56 letters
                std::size_t length = std::min<std::size_t>(56, text.size() - at);
                if (at + length < text.size()) length = text.rfind(' ', at + length) - at;
                SDL_RenderDebugText(renderer, 16, 72 + static_cast<float>(line) * 12, text.substr(at, length).c_str());
                at += length + 1;
            }
            SDL_RenderPresent(renderer);
        };
        if (!file.empty()) {
            draw("Copying the game, one moment...");
            ready = bdu2005::import_iso(from_utf8(file.c_str()), disc, message);
        }
        draw(message);
        SDL_Delay(15);
    }
    SDL_DestroyRenderer(renderer);
    return ready;
}

/// The folder with the game, imported now if needed. Empty when the player gave up.
fs::path find_game(SDL_Window* window, const Options& o, const fs::path& data) {
    if (!o.disc.empty()) return o.disc;
    const fs::path disc = data / "disc";
    std::string error;
    if (!o.iso.empty()) {
        if (bdu2005::import_iso(o.iso, disc, error)) return disc;
        show_error(window, error);
    }
    if (bdu2005::has_game(disc)) return disc;
    const char* base = SDL_GetBasePath();
    const fs::path nearby = bdu2005::find_iso(base != nullptr ? from_utf8(base) : fs::current_path());
    if (!nearby.empty() && bdu2005::import_iso(nearby, disc, error)) return disc;
    if (o.screen.hidden) return {};
    return ask_for_iso(window, disc) ? disc : fs::path{};
}

// ---- main loop ----------------------------------------------------------------------------------

bdu2005::Audio* g_audio = nullptr;  // the kernel's sink is a plain function

int play(const Options& o, const fs::path& disc, const fs::path& data) {
    bdu2005::Session session({.disc = disc, .memstick = data / "ms0", .cheats = o.cheats});
    session.kernel().set_movie_decoder(bdu2005::make_system_movie_decoder());
    const auto screen = bdu2005::Screen::create(session, o.screen);
    SDL_Window* window = screen->window();
    bdu2005::Audio audio;
    g_audio = &audio;
    if (!o.fast)
        session.kernel().set_audio_sink([](const std::int16_t* samples, std::uint32_t frames) { g_audio->play(samples, frames); });

    bdu2005::Remote remote(o.remote, session.runtime(), [&](const fs::path& file) { screen->capture(file); });
    const bool testing = o.frames > 0 || !o.remote.empty();
    SDL_Gamepad* gamepad = nullptr;
    bool running = true;
    bool fullscreen = false;
    bdu2005::RateGovernor governor;
    int frame = 0;
    int late = 0;  // frames that took longer than one vblank
    int shown_flips = 0;
    double busiest = 0;
    auto next = Clock::now();
    auto window_start = next;
    while (running && (o.frames == 0 || frame < o.frames)) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) running = false;
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                const bool alt_enter = event.key.scancode == SDL_SCANCODE_RETURN && (event.key.mod & SDL_KMOD_ALT) != 0;
                if (event.key.scancode == SDL_SCANCODE_F11 || alt_enter) SDL_SetWindowFullscreen(window, fullscreen = !fullscreen);
                if (event.key.scancode == SDL_SCANCODE_F10 && o.cheats) bdu2005::skip_module(session.runtime().memory());
                if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
                    if (fullscreen) SDL_SetWindowFullscreen(window, fullscreen = false);
                    else running = false;
                }
            }
            if (event.type == SDL_EVENT_AUDIO_DEVICE_ADDED) audio.connect();
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && gamepad == nullptr) gamepad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && gamepad != nullptr && SDL_GetGamepadID(gamepad) == event.gdevice.which) {
                SDL_CloseGamepad(gamepad);
                gamepad = nullptr;
            }
        }
        bdu2005::Pad pad = testing ? o.script.at(frame) : read_input(gamepad);
        if (!o.remote.empty()) {
            const auto asked = Clock::now();
            if (!remote.next(pad)) break;
            next += Clock::now() - asked;  // the wait for a command is not the game's fault
        }
        session.kernel().set_pad(pad.buttons, pad.x, pad.y);

        const auto began = Clock::now();
        const bool alive = session.frame(o.fast ? 1000.0 : 40.0);
        bdu2005::set_game_rate(session.runtime().memory(),
                               governor.update(o.rate, std::chrono::duration<double, std::milli>(Clock::now() - began).count(),
                                               session.kernel().display().flips));
        screen->present();
        ++frame;
        const double took = std::chrono::duration<double, std::milli>(Clock::now() - began).count();
        busiest = std::max(busiest, took);
        if (took > 16.6) ++late;

        if (!o.dump.empty() && (!alive || frame == o.frames || (o.dump_every > 0 && frame % o.dump_every == 0)))
            screen->capture(o.dump.string() + "." + std::to_string(frame) + ".ppm");
        if (!alive) {
            show_error(window, "The game stopped: " + session.kernel().halt_reason());
            return 1;
        }
        if (frame % 60 == 0) {
            const auto now = Clock::now();
            const double seconds = std::chrono::duration<double>(now - window_start).count();
            const int flips = static_cast<int>(session.kernel().display().flips);
            const int fps = static_cast<int>((flips - shown_flips) / seconds + 0.5);
            shown_flips = flips;
            window_start = now;
            if (testing)
                std::cout << "[frame " << frame << "] speed=" << static_cast<int>(6000 / 59.94 / seconds + 0.5) << "% game_fps=" << fps
                          << " worst_ms=" << busiest << " late=" << late << " skipped=" << screen->skipped()
                          << " audio_gaps=" << audio.gaps() << " audio_ms=" << audio.reserve_ms() << std::endl;
            busiest = 0;
            late = 0;
        }
        if (o.fast) continue;
        next += kVblank;
        const auto now = Clock::now();
        if (next > now) SDL_DelayPrecise(static_cast<Uint64>((next - now).count()));
        else if (now - next > std::chrono::milliseconds(100)) next = now;  // too late to catch up
    }
    if (gamepad != nullptr) SDL_CloseGamepad(gamepad);
    session.kernel().set_audio_sink(nullptr);
    return 0;
}

int run(const Options& o) {
    fs::path data = o.data;
    if (data.empty()) {
        char* folder = SDL_GetPrefPath("bdu2005", "bdu2005");
        if (folder == nullptr) throw std::runtime_error(std::string("no folder for the saves: ") + SDL_GetError());
        data = from_utf8(folder);
        SDL_free(folder);
    }
    const SDL_WindowFlags hidden = o.screen.hidden ? SDL_WINDOW_HIDDEN : 0;
    // The renderer of the import screen may replace the window's graphics, so the game gets its own window.
    SDL_Window* first = SDL_CreateWindow("bdu2005", kWidth * 2, kHeight * 2, hidden);
    const fs::path disc = find_game(first, o, data);
    SDL_DestroyWindow(first);
    if (disc.empty()) return o.screen.hidden ? 1 : 0;
    std::cerr << "[app] saves in " << to_utf8(data / "ms0") << '\n';
    return play(o, disc, data);
}

}  // namespace

int main(int argc, char** argv) {
    std::cout << "bdu2005 " << bdu2005::version() << std::endl;
    Options options;
    if (!parse(argc, argv, options)) {
        std::cerr << "usage: bdu2005 [game.iso] [--data folder] [--scale n] [--software] [--fps auto|30|60] [--cheats]\n"
                     "tests: --frames n [--hidden] [--fast] [--disc folder] [--dump prefix] [--dump-every n] [--press frame:hex:length] [--remote file] [--threads 0]\n";
        return 2;
    }
    g_silent = options.screen.hidden;
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        std::cerr << "SDL: " << SDL_GetError() << '\n';
        return 1;
    }
    int result = 1;
    try {
        result = run(options);
    } catch (const std::exception& e) {
        show_error(nullptr, e.what());
    }
    SDL_Quit();
    return result;
}
