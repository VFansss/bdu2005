#pragma once

#include "direct_touch.hpp"
#include "input_script.hpp"

#include "kernel.hpp"

#include "psprecomp/runtime.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace bomb2k5 {

/// One run of the game: the PSP's memory, its emulated system and Smart Bomb loaded in it.
/// The same object serves the window, the headless runner and the browser. One at a time: the runtime
/// underneath keeps global state.
class Session {
public:
    struct Config {
        std::filesystem::path disc;      // folder with the content of the player's disc
        std::filesystem::path memstick;  // folder that acts as the Memory Stick
        std::filesystem::path debug_memstick = {};  // the one of debug mode, which must not touch the real saves
        bool debug = false;              // start in debug mode
        bool jit = false;                // translate the game while it runs: WebAssembly, and ARM64 as an experiment
        bool jit_in_background = true;   // false where nothing runs between two frames, as in Node
        std::optional<std::uint32_t> seed = {};  // the same for every bomb; without it each one is new. See bomb_seed.hpp
        bool simulated_clock = false;    // tests: two runs with the same input are equal, frame by frame
        std::filesystem::path manifest = {};  // browser only: list of the disc's files, which the page reads on demand
    };

    /// Loads the executable. Throws std::runtime_error with a readable reason.
    explicit Session(const Config& config);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    /// Turns a finger on the picture into buttons, where the game can be touched. Once for each frame, before set_pad.
    void read_finger(Pad& pad);
    /// The input for the next frame.
    void set_pad(const Pad& pad);
    /// Runs one vblank (1/59.94 s) of the game, for at most `budget_ms`. False when the game has stopped.
    bool frame(double budget_ms);

    /// The minigame being played, or "Menu", "Bomb" or "Scene", for the buttons on the screen. See DirectTouch.
    /// A movie file is a scene too: Start skips both.
    [[nodiscard]] std::string_view minigame() const { return movie_left_ > 0 ? "Scene" : touch_.minigame(); }

    /// The stick that a finger on the picture is moving, to show where its middle is.
    [[nodiscard]] std::optional<FingerStick> finger_stick() const { return touch_.stick(); }

    /// Debug mode: other saves, every mode open, and the cheats of cheats.hpp. It lasts until the end of the session, because
    /// progress made with cheats must not reach the real saves.
    void enable_debug();
    [[nodiscard]] bool debug() const { return debug_; }
    /// Defuses the module on screen. Only in debug mode.
    void skip_module();

    /// Turns the translation of `Config::jit` on or off while the game runs, where there is one.
    void set_jit(bool on);

    pspweb::Kernel& kernel() { return *kernel_; }
    psprecomp::Runtime& runtime() { return *runtime_; }

private:
    std::unique_ptr<psprecomp::Runtime> runtime_;
    std::unique_ptr<pspweb::Kernel> kernel_;
    Config config_;
    DirectTouch touch_;
    bool cheats_ready_ = false;
    bool debug_ = false;
    bool translating_ = false;
    int movie_left_ = 0;   // vblanks for which the last picture of a movie counts as playing
    bool typing_ = false;  // a name, see player_name.hpp
};

}  // namespace bomb2k5
