// SPDX-License-Identifier: MIT
#pragma once

#include "wasm_writer.hpp"

#include "psprecomp/decoder.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace regionjit {

/// What the translator needs to know about the program and about where things are in WebAssembly's memory.
struct Environment {
    std::function<std::uint32_t(std::uint32_t)> read_code;                 // a word of the program
    std::function<bool(std::uint32_t)> is_code;                            // may be translated
    std::function<bool(std::uint32_t)> is_registered;                      // the host's: never entered
    std::function<std::uint32_t(const psprecomp::DecodedInstruction&)> keep;  // returns the address for the helper
    std::uint32_t context = 0;                                             // address of the AllegrexContext
    std::uint32_t ram = 0;                                                 // address of the PSP's memory
    std::uint32_t ram_size = 0;
};

/// A region's function takes the index of the block where to start and returns the next guest address, plus:
constexpr std::uint32_t kPrefixPending = 1;  // a VFPU prefix waits for the next instruction
constexpr std::uint32_t kFailed = 2;         // an instruction could not run: the runtime has stopped

/// Second argument of the memory helper's (kind, address, value).
enum class Slow : std::uint32_t { Load8, Load16, Load32, LoadLeft, LoadRight, Store8, Store16, Store32, StoreLeft, StoreRight, FloatToWord };

struct Region {
    std::vector<std::uint32_t> blocks;  // guest address of each block, in the order of its index
    Bytes function;                     // body, with its locals; empty: nothing to translate here
};

[[nodiscard]] Region translate(const Environment& environment, std::uint32_t entry);

/// Joins functions in one module. It imports e.m (memory), e.o (instruction helper) and e.s (memory helper), and
/// exports the functions as "0", "1"...
[[nodiscard]] std::vector<std::uint8_t> make_module(const std::vector<Region>& regions, std::uint32_t memory_pages, bool shared);

}  // namespace regionjit
