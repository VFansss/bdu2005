// SPDX-License-Identifier: MIT
// Translates whole functions of a PSP program into WebAssembly while it runs. Each region (the code reachable
// from one hot address without calls) becomes one WebAssembly function, so jumps inside it cost nothing.
// Rare instructions call the interpreter, and code that is not translated yet runs in it.
#pragma once

#include "psprecomp/runtime.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace regionjit {

struct Config {
    std::uint32_t code_start = 0;  // only code in this range is translated, and it must never change
    std::uint32_t code_end = 0;
    std::uint32_t threshold = 40;  // runs of a block in the interpreter before its region is translated
    bool background = true;        // compile without stopping the game; false: at once (tests, Node)
};

struct Stats {
    std::uint64_t regions = 0;
    std::uint64_t blocks = 0;
    std::uint64_t modules = 0;
    std::uint64_t failed = 0;            // modules that WebAssembly refused
    std::uint64_t bytes = 0;             // of WebAssembly
    std::uint64_t calls = 0;             // of translated regions
    std::uint64_t interpreted = 0;       // blocks run by the interpreter
    std::map<int, std::uint64_t> helpers;  // psprecomp::OpcodeKind -> runs through the interpreter, if counted
};

/// False where WebAssembly cannot be generated: native builds, or a browser that forbids it.
[[nodiscard]] bool available();

/// Prepares for a loaded program. Its imports must already be registered in the runtime.
void start(psprecomp::Runtime& runtime, const Config& config);

/// Handler for psprecomp::set_runtime_missing_code_handler.
void run(psprecomp::Runtime& runtime, psprecomp::AllegrexContext& ctx);

/// Hands the regions found since the last call to the compiler. Call it once per frame.
void compile_pending();

[[nodiscard]] Stats stats();
void count_helpers(bool on);  // slower: only to find what is worth translating

}  // namespace regionjit
