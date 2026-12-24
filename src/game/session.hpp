#pragma once

#include "kernel.hpp"

#include "psprecomp/runtime.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace bdu2005 {

/// One run of the game: the PSP's memory, its emulated system and Smart Bomb loaded in it.
/// The same object serves the window, the headless runner and the browser. One at a time: the runtime
/// underneath keeps global state.
class Session {
public:
    struct Config {
        std::filesystem::path disc;      // folder with the content of the player's disc
        std::filesystem::path memstick;  // folder that acts as the Memory Stick
        bool cheats = false;             // see cheats.hpp
        bool jit = false;                // translate the game while it runs: WebAssembly, and ARM64 as an experiment
        bool jit_in_background = true;   // false where nothing runs between two frames, as in Node
        std::filesystem::path manifest = {};  // browser only: list of the disc's files, which the page reads on demand
    };

    /// Loads the executable. Throws std::runtime_error with a readable reason.
    explicit Session(const Config& config);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    /// Runs one vblank (1/59.94 s) of the game, for at most `budget_ms`. False when the game has stopped.
    bool frame(double budget_ms);

    pspweb::Kernel& kernel() { return *kernel_; }
    psprecomp::Runtime& runtime() { return *runtime_; }

private:
    std::unique_ptr<psprecomp::Runtime> runtime_;
    std::unique_ptr<pspweb::Kernel> kernel_;
    bool translating_ = false;
};

}  // namespace bdu2005
