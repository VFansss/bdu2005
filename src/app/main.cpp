// The game in a window: SDL3 for the window, input and sound, OpenGL for the picture.
#ifdef __ANDROID__
#include "android.hpp"
#endif
#include "audio.hpp"
#include "bomb_seed.hpp"
#include "debug_mode.hpp"
#include "frame_rate.hpp"
#include "input_script.hpp"
#include "options_menu.hpp"
#include "name_keyboard.hpp"
#include "overlay.hpp"
#include "player_name.hpp"
#include "player_files.hpp"
#include "region_jit.hpp"
#include "remote.hpp"
#include "screen.hpp"
#include "session.hpp"
#include "settings.hpp"
#ifdef _WIN32
#include "sync_link.hpp"
#endif
#include "sync_screen.hpp"
#include "system_movie_decoder.hpp"
#include "version.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr int kWidth = 480;
constexpr int kHeight = 272;
constexpr std::chrono::nanoseconds kVblank{16'683'333};  // 59.94 Hz, whatever the monitor does

fs::path from_utf8(const char* text) { return fs::path(reinterpret_cast<const char8_t*>(text)); }

using bomb2k5::Settings;

/// The settings in the game's OPTIONS menu, in order. The resolution takes two lines.
constexpr std::array<std::size_t, 6> kOptionRows{Settings::kRate, Settings::kFps, Settings::kScale, Settings::kScale, Settings::kIntro, Settings::kFull};
#ifdef __ANDROID__
constexpr bool kAlwaysFull = true;  // no windows there
#else
constexpr bool kAlwaysFull = false;
#endif

/// Short texts, in the capitals of the game's menus. `sync`: after them, the one that opens Memory Card Sync.
std::vector<bomb2k5::OptionsMenu::Row> option_rows(const Settings& s, const bomb2k5::Screen& screen, bool sync) {
    using bomb2k5::RateMode;
    const auto on_off = [](bool on) { return std::string(on ? "ON" : "OFF"); };
    const bool fixed = screen.max_scale() <= 1;
    const int scale = fixed ? 1 : s.scale == 0 ? screen.scale() : s.scale;
    std::vector<bomb2k5::OptionsMenu::Row> rows{
        {std::string("FRAME RATE ") + (s.rate == RateMode::k30 ? "30" : s.rate == RateMode::k60 ? "60" : "AUTO")},
        {"FPS COUNTER " + on_off(s.show_fps)},
        {"RESOLUTION " + (s.scale == 0 && !fixed ? "AUTO" : std::to_string(scale) + "X")},
        {std::to_string(480 * scale) + " X " + std::to_string(272 * scale), false},
        {"SKIP INTRO " + on_off(s.skip_intro)},
        {"FULL SCREEN " + on_off(s.fullscreen)},
    };
    if (kAlwaysFull) rows.pop_back();
    if (sync) rows.push_back({"SAVE SYNC"});
    return rows;
}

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
    bomb2k5::Screen::Options screen;
    std::optional<bomb2k5::RateMode> rate;  // instead of the one in the settings
    bool debug = false;  // start in debug mode
    bool skip_intro = false;  // even when the settings do not say it
    bool jit = regionjit::available();
    std::optional<std::uint32_t> seed;  // the same for every bomb
    bool fast = false;   // tests: do not wait for the clock
    bool keyboard = false;  // tests: ask for the name of a profile, as in a real game
    bool simulated_clock = false;  // tests: equal runs, see Session::Config
    bomb2k5::InputScript script;
    fs::path remote;     // file with commands, see remote.hpp
    std::string relay = BOMB2K5_RELAY_URL;  // of Memory Card Sync; empty: there is none
};

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        if (flag == "--hidden") { o.screen.hidden = true; continue; }
        if (flag == "--software") { o.screen.software = true; continue; }
        if (flag == "--debug") { o.debug = true; continue; }
        if (flag == "--skip-intro") { o.skip_intro = true; continue; }
        if (flag == "--ask-name") { o.keyboard = true; continue; }
        if (flag == "--fast") { o.fast = true; continue; }
        if (flag == "--simulated-clock") { o.simulated_clock = o.fast = true; continue; }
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
            if (rate == "30") o.rate = bomb2k5::RateMode::k30;
            else if (rate == "60") o.rate = bomb2k5::RateMode::k60;
            else if (rate == "auto") o.rate = bomb2k5::RateMode::kAutomatic;
            else return false;
        }
        else if (flag == "--jit") o.jit = std::atoi(value) != 0;
        else if (flag == "--seed") o.seed = static_cast<std::uint32_t>(std::strtoul(value, nullptr, 10));
        else if (flag == "--scale") o.screen.scale = std::atoi(value);
        else if (flag == "--threads") o.screen.threads = std::atoi(value) != 0;
        else if (flag == "--remote") o.remote = from_utf8(value);
        else if (flag == "--relay") o.relay = value;
        else if (flag == "--press") { if (!o.script.add(value)) return false; }
        else return false;
    }
    return true;
}

bool g_silent = false;  // tests: nobody is there to close a message

void show_error(SDL_Window* window, const std::string& text) {
    std::cerr << "[app] " << text << std::endl;
    if (!g_silent)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "bomb2k5", text.c_str(), window);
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

/// `typing`: the keys of the keyboard are letters, not buttons.
bomb2k5::Pad read_input(SDL_Gamepad* gamepad, bool typing) {
    bomb2k5::Pad pad;
    static constexpr bool kNoKeys[SDL_SCANCODE_COUNT] = {};
    const bool* keys = typing ? kNoKeys : SDL_GetKeyboardState(nullptr);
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

std::optional<bomb2k5::Overlay::Key> menu_key(const SDL_Event& event) {
    using Key = bomb2k5::Overlay::Key;
    if (event.type == SDL_EVENT_KEY_DOWN) {
        switch (event.key.scancode) {
            case SDL_SCANCODE_UP: return Key::kUp;
            case SDL_SCANCODE_DOWN: return Key::kDown;
            case SDL_SCANCODE_LEFT: return Key::kLeft;
            case SDL_SCANCODE_RIGHT: return Key::kRight;
            case SDL_SCANCODE_RETURN: case SDL_SCANCODE_Z: return Key::kConfirm;
            case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_F1: case SDL_SCANCODE_X: return Key::kBack;
            default: return {};
        }
    }
    if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        switch (event.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: return Key::kUp;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return Key::kDown;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return Key::kLeft;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return Key::kRight;
            case SDL_GAMEPAD_BUTTON_SOUTH: return Key::kConfirm;
            case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return Key::kBack;
            default: return {};
        }
    }
    return {};
}

/// A key pressed or a text typed while the keyboard for the name is open. `fresh`: a key was pressed since it opened;
/// before that, letters come from the key held to open it.
void type_name(const SDL_Event& event, bomb2k5::NameKeyboard& keyboard, bool& fresh) {
    if (event.type == SDL_EVENT_TEXT_INPUT && fresh)
        for (const char* letter = event.text.text; *letter != 0; ++letter) keyboard.type(*letter);
    if (event.type != SDL_EVENT_KEY_DOWN || (event.key.repeat && !fresh)) return;
    fresh = true;
    switch (event.key.scancode) {
        case SDL_SCANCODE_UP: keyboard.move(0, -1); break;
        case SDL_SCANCODE_DOWN: keyboard.move(0, 1); break;
        case SDL_SCANCODE_LEFT: keyboard.move(-1, 0); break;
        case SDL_SCANCODE_RIGHT: keyboard.move(1, 0); break;
        case SDL_SCANCODE_BACKSPACE: keyboard.erase(); break;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: keyboard.done(); break;
        case SDL_SCANCODE_ESCAPE: keyboard.cancel(); break;
        default: break;
    }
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
            SDL_RenderDebugText(renderer, 16, 24, "bomb2k5 needs your own copy of the game:");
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
            ready = bomb2k5::import_iso(from_utf8(file.c_str()), disc, message);
        }
        draw(message);
        SDL_Delay(15);
    }
    SDL_DestroyRenderer(renderer);
    return ready;
}

/// The mouse or the first finger on the picture.
class Finger {
public:
    void handle(const SDL_Event& event) {
        // SDL also makes a mouse of the first finger, which is left out here.
        const auto left = [&] { return event.button.button == SDL_BUTTON_LEFT && event.button.which != SDL_TOUCH_MOUSEID; };
        switch (event.type) {
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (left()) press(kMouse, event.button.windowID, event.button.x, event.button.y);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (id_ == kMouse) move(event.motion.windowID, event.motion.x, event.motion.y);
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (left() && id_ == kMouse) id_.reset();
            break;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION: {
            int width = 0;
            int height = 0;
            SDL_GetWindowSize(SDL_GetWindowFromID(event.tfinger.windowID), &width, &height);
            const float x = event.tfinger.x * static_cast<float>(width);
            const float y = event.tfinger.y * static_cast<float>(height);
            if (event.type == SDL_EVENT_FINGER_DOWN) press(event.tfinger.fingerID, event.tfinger.windowID, x, y);
            else if (id_ == event.tfinger.fingerID) move(event.tfinger.windowID, x, y);
            break;
        }
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            if (id_ == event.tfinger.fingerID) id_.reset();
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            id_.reset();
            break;
        default:
            break;
        }
    }
    void add_to(bomb2k5::Pad& pad) {
        pad.finger = id_ || touched_;  // also when it was too quick for a frame
        touched_ = false;
        pad.finger_x = x_;
        pad.finger_y = y_;
    }

private:
    static constexpr SDL_FingerID kMouse = 0;  // no finger has this number

    void press(SDL_FingerID id, SDL_WindowID window, float x, float y) {
        if (id_) return;
        id_ = id;
        touched_ = true;
        move(window, x, y);
    }
    /// The picture is as large as the window allows, in the middle.
    void move(SDL_WindowID id, float x, float y) {
        int width = 0;
        int height = 0;
        if (!SDL_GetWindowSize(SDL_GetWindowFromID(id), &width, &height) || width <= 0 || height <= 0) return;
        const float scale = std::min(static_cast<float>(width) / kWidth, static_cast<float>(height) / kHeight);
        x_ = (x - static_cast<float>(width) / 2) / scale + kWidth / 2.0F;
        y_ = (y - static_cast<float>(height) / 2) / scale + kHeight / 2.0F;
    }

    std::optional<SDL_FingerID> id_;
    bool touched_ = false;
    float x_ = 0;
    float y_ = 0;
};

/// The finger of the tests: sends SDL the events of a touch screen. `pad` as in Remote.
class TestFinger {
public:
    void set(SDL_Window* window, const bomb2k5::Pad& pad) {
        if (!pad.finger && !down_) return;
        int width = 0;
        int height = 0;
        SDL_GetWindowSize(window, &width, &height);
        if (width <= 0 || height <= 0) return;
        SDL_Event event{};
        event.type = !pad.finger ? SDL_EVENT_FINGER_UP : down_ ? SDL_EVENT_FINGER_MOTION : SDL_EVENT_FINGER_DOWN;
        if (pad.finger) {
            const float scale = std::min(static_cast<float>(width) / kWidth, static_cast<float>(height) / kHeight);
            x_ = 0.5F + (pad.finger_x - kWidth / 2.0F) * scale / static_cast<float>(width);
            y_ = 0.5F + (pad.finger_y - kHeight / 2.0F) * scale / static_cast<float>(height);
        }
        event.tfinger.touchID = 1;
        event.tfinger.fingerID = 1;
        event.tfinger.windowID = SDL_GetWindowID(window);
        event.tfinger.x = x_;
        event.tfinger.y = y_;
        event.tfinger.pressure = pad.finger ? 1.0F : 0.0F;
        SDL_PushEvent(&event);
        down_ = pad.finger;
    }

private:
    bool down_ = false;
    float x_ = 0;
    float y_ = 0;
};

/// The folder with the game, imported now if needed. Empty when the player gave up.
fs::path find_game(SDL_Window* window, const Options& o, const fs::path& data) {
    const fs::path disc = data / "disc";
    std::string error;
    if (!o.iso.empty()) {
        if (bomb2k5::import_iso(o.iso, disc, error)) return disc;
        show_error(window, error);
    }
    if (bomb2k5::has_game(disc)) return disc;
    const char* base = SDL_GetBasePath();
    const fs::path nearby = bomb2k5::find_iso(base != nullptr ? from_utf8(base) : fs::current_path());
    if (!nearby.empty() && bomb2k5::import_iso(nearby, disc, error)) return disc;
    if (o.screen.hidden) return {};
    return ask_for_iso(window, disc) ? disc : fs::path{};
}

// ---- main loop ----------------------------------------------------------------------------------

bomb2k5::Audio* g_audio = nullptr;  // the kernel's sink is a plain function
bool g_start_again = false;         // with the save that has arrived

int play(const Options& o, const fs::path& disc, const fs::path& data) {
    const bool testing = o.frames > 0 || !o.remote.empty();
    const fs::path settings_file = data / "settings.txt";
    bomb2k5::Settings settings;
    if (!testing) settings.load(settings_file);
    bomb2k5::Screen::Options screen_options = o.screen;
    if (o.screen.scale == 0) screen_options.scale = settings.scale;

    const bool skip_intro = o.skip_intro || settings.skip_intro;
    bomb2k5::Session session({.disc = disc, .memstick = data / "ms0", .debug_memstick = data / "ms0_debug", .debug = o.debug, .jit = o.jit, .seed = o.seed, .skip_intro = skip_intro, .simulated_clock = o.simulated_clock});
    if (!skip_intro) session.kernel().set_movie_decoder(bomb2k5::make_system_movie_decoder());
    const auto screen = bomb2k5::Screen::create(session, screen_options);
    SDL_Window* window = screen->window();
    bomb2k5::Audio audio;
    g_audio = &audio;
    if (!o.fast)
        session.kernel().set_audio_sink([](const std::int16_t* samples, std::uint32_t frames) { g_audio->play(samples, frames); });

    TestFinger test_finger;
    bomb2k5::Remote remote(o.remote, session, [&](const fs::path& file) { screen->capture(file); },
                          [&](const bomb2k5::Pad& pad) { test_finger.set(window, pad); });
    SDL_Gamepad* gamepad = nullptr;
    bool running = true;
    bomb2k5::RateGovernor governor;
    bomb2k5::Overlay overlay;
    bomb2k5::OptionsMenu options;
    bomb2k5::KonamiCode konami;
    bomb2k5::MenuDetector menus;
    std::uint32_t buttons_before = 0;
    std::uint32_t ignored = 0;  // buttons the game must not see until they are released
    bool finger_ignored = false;  // the same for the click or the finger
    bool finger_before = false;
    int fps = 0;
    int speed = 100;
    int bombs = 0;  // those whose seed was already shown
    const auto set_title = [&] { SDL_SetWindowTitle(window, session.debug() ? "bomb2k5 [DEBUG]" : "bomb2k5"); };
    const auto apply = [&] {
        screen->set_scale(settings.scale);
        SDL_SetWindowFullscreen(window, settings.fullscreen || kAlwaysFull);
        if (!testing) settings.save(settings_file);
    };
    std::optional<bomb2k5::NameKeyboard> keyboard;  // open while the game waits for a name
    bool typed = false;
    bomb2k5::let_player_type(!testing || o.keyboard);
    std::unique_ptr<bomb2k5::SyncLink> sync_link;
#ifdef _WIN32
    sync_link = bomb2k5::make_sync_link(data / "ms0", data, o.relay);
#endif
    std::optional<bomb2k5::SyncScreen> sync;  // open: the game stands still
    const auto show_overlay = [&] {
        const auto* keys = keyboard ? &*keyboard : sync ? sync->keyboard() : nullptr;
        if (overlay.update({settings, screen->scale(), screen->max_scale(), fps, speed, session.debug(), bomb2k5::bomb_seed(), keys, sync ? &sync->view() : nullptr}))
            screen->set_overlay(overlay.picture());
    };
    const auto show_menu = [&](bool open) {
        if (open) overlay.open();
        else overlay.close();
        audio.set_paused(open);
    };
    if (settings.fullscreen || kAlwaysFull) SDL_SetWindowFullscreen(window, true);
    set_title();
    if (!testing && !kAlwaysFull) overlay.say("F1: settings", 300);
    Finger finger;
    int frame = 0;
    int window_frame = 0;  // the first of those measured together
    int late = 0;  // frames that took longer than one vblank
    int shown_flips = 0;
    double busiest = 0;
    auto next = Clock::now();
    auto window_start = next;
    while (running && (o.frames == 0 || frame < o.frames)) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) running = false;
            if (keyboard) type_name(event, *keyboard, typed);
            if (sync && sync->keyboard() != nullptr) type_name(event, *sync->keyboard(), typed);
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (event.key.scancode == SDL_SCANCODE_F1 && !keyboard && !sync && !overlay.is_open()) {
                    show_menu(true);
                    continue;
                }
                const bool alt_enter = event.key.scancode == SDL_SCANCODE_RETURN && (event.key.mod & SDL_KMOD_ALT) != 0;
                if (event.key.scancode == SDL_SCANCODE_F11 || alt_enter) {
                    settings.fullscreen = !settings.fullscreen;
                    apply();
                    continue;
                }
                if (event.key.scancode == SDL_SCANCODE_F10) session.skip_module();
                if (event.key.scancode == SDL_SCANCODE_ESCAPE && sync) {
                    if (sync->keyboard() == nullptr) sync->back();
                } else if (event.key.scancode == SDL_SCANCODE_ESCAPE && !overlay.is_open() && !keyboard) {
                    if (settings.fullscreen) {
                        settings.fullscreen = false;
                        apply();
                    } else {
                        running = false;
                    }
                }
            }
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK && !overlay.is_open() && !keyboard && !sync) {
                show_menu(true);
                continue;
            }
            if (overlay.is_open()) {
                if (const auto key = menu_key(event); key && overlay.press(*key, settings, screen->max_scale())) apply();
                if (!overlay.is_open()) {
                    show_menu(false);
                    ignored = ~0u;  // the button that closed the menu is not for the game
                }
            }
            finger.handle(event);
            if (event.type == SDL_EVENT_AUDIO_DEVICE_ADDED) audio.connect();
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && gamepad == nullptr) gamepad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && gamepad != nullptr && SDL_GetGamepadID(gamepad) == event.gdevice.which) {
                SDL_CloseGamepad(gamepad);
                gamepad = nullptr;
            }
        }
        bomb2k5::Pad pad = testing ? o.script.at(frame) : read_input(gamepad, keyboard.has_value() || (sync && sync->keyboard() != nullptr));
        finger.add_to(pad);
#ifdef __ANDROID__
        if (pad.buttons != 0 || std::abs(pad.x - 128) > 40 || std::abs(pad.y - 128) > 40) bomb2k5::android::physical_input();
        bomb2k5::android::set_minigame(session.minigame());
        bomb2k5::android::set_finger_stick(session.finger_stick());
        if (!settings.show_fps) bomb2k5::android::set_speed("");
        else if (frame % 30 == 0)
            bomb2k5::android::set_speed(std::to_string(fps) + " FPS \u2022 " + (o.jit ? "JIT " + std::to_string(regionjit::stats().blocks) + "b" + (regionjit::stats().restarts > 0u ? " \u00d7" + std::to_string(regionjit::stats().restarts + 1u) : "") : "INT"));
        if (const auto problem = bomb2k5::take_movie_problem(); !problem.empty()) overlay.say("Movies skipped: " + problem, 600);
        if (bomb2k5::android::exit_requested()) break;
        const bomb2k5::Pad touch = bomb2k5::android::touch();
        pad.buttons |= touch.buttons;
        if (touch.x != 128 || touch.y != 128) {
            pad.x = touch.x;
            pad.y = touch.y;
        }
#endif
        if (!o.remote.empty()) {
            const auto asked = Clock::now();
            if (!remote.next(pad)) break;
            next += Clock::now() - asked;  // the wait for a command is not the game's fault
        }
        finger_ignored = finger_ignored && pad.finger;
        if (finger_ignored) pad.finger = false;
        if (overlay.is_open() && pad.finger && !finger_before) {
            if (overlay.tap(static_cast<float>(pad.finger_x), static_cast<float>(pad.finger_y), settings, screen->max_scale())) apply();
            if (!overlay.is_open()) {
                show_menu(false);
                pad.finger = false;
                finger_ignored = true;
            }
        }
        finger_before = pad.finger;
        if (sync) {
            const bool writing = sync->keyboard() != nullptr;
            sync->update(pad);
            if (!writing && sync->keyboard() != nullptr) {
                typed = false;
                SDL_StartTextInput(window);
            } else if (writing && sync->keyboard() == nullptr) {
                SDL_StopTextInput(window);
            }
            if (sync->closed()) {
                if (sync->save_changed()) {  // the game still has the old one, and would write it again
                    g_start_again = true;
                    break;
                }
                sync.reset();
                audio.set_paused(false);
                ignored = ~0u;
                pad.finger = false;
                finger_ignored = true;
            }
        }
        if (overlay.is_open() || sync) {
            show_overlay();
            screen->present();
            SDL_Delay(16);
            next = window_start = Clock::now();
            window_frame = frame;
            shown_flips = static_cast<int>(session.kernel().display().flips);
            continue;
        }
        session.read_finger(pad);  // before what follows, which hides from the game the buttons of our own entries
        const auto request = bomb2k5::name_request();
#ifdef __ANDROID__
        if (request) {
            if (const auto name = bomb2k5::android::ask_name(*request)) bomb2k5::answer_name(*name);
            pad = {};
        }
#else
        if (request && !keyboard) {
            keyboard.emplace(request->text, request->limit);
            typed = false;
            SDL_StartTextInput(window);
        }
        if (keyboard) {
            using State = bomb2k5::NameKeyboard::State;
            keyboard->update(pad);
            pad = {};
            if (keyboard->state() != State::kOpen) {
                bomb2k5::answer_name(keyboard->state() == State::kDone ? std::optional(keyboard->text()) : std::nullopt);
                keyboard.reset();
                SDL_StopTextInput(window);
                ignored = ~0u;  // the button that closed it is not for the game
                finger_ignored = true;
            }
        }
#endif
        if (!session.debug() && pad.buttons != buttons_before &&
            konami.feed(pad.buttons, pad.buttons == 0 || menus.in_menu(session.runtime().memory()))) {
            session.enable_debug();
            audio.chime();
            overlay.say("DEBUG MODE: all open, separate saves, F10 or L+R+SELECT defuses", 360);
            set_title();
            std::cerr << "[app] debug mode, saves in " << to_utf8(data / "ms0_debug") << std::endl;
            ignored |= pad.buttons;  // the last Cross would choose something in the menu
        }
        constexpr std::uint32_t kDefuse = pspweb::pad::kL | pspweb::pad::kR | pspweb::pad::kSelect;  // F10 for who has no keyboard
        if ((pad.buttons & kDefuse) == kDefuse && (buttons_before & kDefuse) != kDefuse) session.skip_module();
        buttons_before = pad.buttons;
        ignored &= pad.buttons;
        pad.buttons &= ~ignored;
        const auto rows = option_rows(settings, *screen, sync_link != nullptr);
        if (const auto change = options.update(session.runtime().memory(), pad.buttons, rows)) {
            if (sync_link != nullptr && change->row + 1 == rows.size()) {
                if (session.debug()) {
                    overlay.say("The saves of debug mode cannot be synced", 240);
                } else if (change->by > 0) {
                    sync.emplace(*sync_link);
                    audio.set_paused(true);
                    continue;
                }
            } else if (settings.change(kOptionRows.at(change->row), change->by, screen->max_scale())) {
                apply();
            }
        }
        session.set_pad(pad);

        const auto began = Clock::now();
        const bool alive = session.frame(o.fast ? 1000.0 : bomb2k5::kFrameBudgetMs);
        const auto rate = o.rate.value_or(settings.rate);
        governor.enter(session.minigame());
        bomb2k5::set_game_rate(session.runtime().memory(),
                               governor.update(rate, o.simulated_clock ? 0 : std::chrono::duration<double, std::milli>(Clock::now() - began).count(),
                                               session.kernel().display().flips));
        if (bomb2k5::bombs_started() != bombs) {
            bombs = bomb2k5::bombs_started();
            std::cerr << "[app] bomb with seed " << *bomb2k5::bomb_seed() << std::endl;
            if (session.debug()) overlay.say("SEED " + std::to_string(*bomb2k5::bomb_seed()), 360);
        }
        overlay.tick();
        show_overlay();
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
        if (frame - window_frame >= 60) {
            window_frame = frame;
            const auto now = Clock::now();
            const double seconds = std::chrono::duration<double>(now - window_start).count();
            const int flips = static_cast<int>(session.kernel().display().flips);
            fps = static_cast<int>((flips - shown_flips) / seconds + 0.5);
            shown_flips = flips;
            speed = static_cast<int>(6000 / 59.94 / seconds + 0.5);
            window_start = now;
            if (testing)
                std::cout << "[frame " << frame << "] speed=" << speed << "% game_fps=" << fps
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
        char* folder = SDL_GetPrefPath("bomb2k5", "bomb2k5");
        if (folder == nullptr) throw std::runtime_error(std::string("no folder for the saves: ") + SDL_GetError());
        data = from_utf8(folder);
        SDL_free(folder);
    }
    const SDL_WindowFlags hidden = o.screen.hidden ? SDL_WINDOW_HIDDEN : 0;
    if (!o.disc.empty()) return play(o, o.disc, data);
    // The renderer of the import screen may replace the window's graphics, so the game gets its own window.
    SDL_Window* first = SDL_CreateWindow("bomb2k5", kWidth * 2, kHeight * 2, hidden);
    const fs::path disc = find_game(first, o, data);
    SDL_DestroyWindow(first);
    if (disc.empty()) return o.screen.hidden ? 1 : 0;
    std::cerr << "[app] saves in " << to_utf8(data / "ms0") << '\n';
    return play(o, disc, data);
}

}  // namespace

int main(int argc, char** argv) {
#ifdef __ANDROID__
    bomb2k5::android::log_to_system();
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");  // HOLD MENU leaves the game, never a swipe
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");  // also when the phone keeps its screen upright: without it SDL replaces what the manifest asks
#endif
    std::cout << "bomb2k5 " << bomb2k5::version() << std::endl;
    Options options;
    if (!parse(argc, argv, options)) {
        std::cerr << "usage: bomb2k5 [game.iso] [--data folder] [--scale n] [--software] [--fps auto|30|60] [--seed n] [--jit 0|1] [--debug] [--relay url]\n"
                     "tests: --frames n [--hidden] [--fast] [--ask-name] [--simulated-clock] [--disc folder] [--dump prefix] [--dump-every n] [--press frame:hex:length] [--remote file] [--threads 0]\n";
        return 2;
    }
    g_silent = options.screen.hidden;
    SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");  // the program has its own, see NameKeyboard
#ifdef __ANDROID__
    options.screen.threads = false;  // SDL gives up the picture and takes it back, on the thread that reads the events
#endif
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
#ifdef _WIN32
    if (g_start_again && !g_silent) (void)bomb2k5::start_again(L" --skip-intro");  // the player has just seen the intro
#endif
    return result;
}
