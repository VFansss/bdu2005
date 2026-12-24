// SPDX-License-Identifier: MIT
// Translates whole functions of a PSP program into WebAssembly or ARM64 code while it runs. Each region (the code
// reachable from one hot address without calls) becomes one function, so jumps inside it cost nothing.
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
    std::size_t code_memory = 64u << 20;  // ARM64: when it is full, everything is thrown away and translated again
    bool background = true;        // compile without stopping the game; false: at once (tests, Node)
};

struct Stats {
    std::uint64_t regions = 0;
    std::uint64_t blocks = 0;
    std::uint64_t modules = 0;
    std::uint64_t failed = 0;            // modules that WebAssembly refused, or regions that could not become ARM64 code
    std::uint64_t bytes = 0;             // of generated code
    std::uint64_t restarts = 0;          // times that the memory for ARM64 code was full
    std::uint64_t calls = 0;             // of translated regions
    std::uint64_t interpreted = 0;       // blocks run by the interpreter
    std::map<int, std::uint64_t> helpers;  // psprecomp::OpcodeKind -> runs through the interpreter, if counted
};

/// False where no code can be generated: other processors, or a browser or system that forbids it.
[[nodiscard]] bool available();

/// Prepares for a loaded program. Its imports must already be registered in the runtime.
void start(psprecomp::Runtime& runtime, const Config& config);

/// Handler for psprecomp::set_runtime_missing_code_handler.
void run(psprecomp::Runtime& runtime, psprecomp::AllegrexContext& ctx);

/// Hands the regions found since the last call to the compiler. Call it once per frame.
void compile_pending();

[[nodiscard]] Stats stats();
void count_helpers(bool on);  // slower: only to find what is worth translating

/// Runs ARM64 code on another processor, for tests: see tests/unicorn_machine.hpp.
class Arm64Machine {
public:
    using Helper = std::uint32_t (*)(std::uint32_t, std::uint32_t, std::uint32_t);
    virtual ~Arm64Machine() = default;
    /// Code memory of `size` bytes. At the two addresses in `places` the machine must call the helpers.
    virtual void prepare(std::uint8_t* code, std::size_t size, const std::uint8_t* const places[2], const Helper helpers[2]) = 0;
    /// Lets the code read and write this memory of the program.
    virtual void share(void* memory, std::size_t size) = 0;
    virtual void changed(const std::uint8_t* code, std::size_t size) = 0;
    /// Calls the C function uint32_t(const void*, void*) at `function`.
    virtual std::uint32_t call(const std::uint8_t* function, const void* first, void* second) = 0;
};
void set_arm64_machine(Arm64Machine* machine);  // before start()

}  // namespace regionjit
