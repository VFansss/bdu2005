// SPDX-License-Identifier: MIT
// Turns the functions made by region_translator (the body of a WebAssembly function) into ARM64 code.
// It knows only the instructions and the shapes which that translator writes, and refuses anything else.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace regionjit::arm64 {

/// Where the translator is told that things are: the compiler replaces these with registers.
constexpr std::uint32_t kContextWindow = 0x00100000;
constexpr std::uint32_t kRamWindow = 0x10000000;

/// What the generated code needs while it runs.
struct Links {
    void* context = nullptr;
    void* ram = nullptr;
    const void* entries = nullptr;  // one Entry for each word of guest code
    std::uint32_t dispatches = 0;   // regions that may still run; what is left when the code returns
};

/// Where a guest address continues in generated code. Null: not translated.
struct Entry {
    const void* code = nullptr;
    std::uint64_t unused = 0;
};
static_assert(sizeof(Entry) == 16);

/// Code shared by all regions, at the start of the code memory. Positions are in words.
struct Stubs {
    std::vector<std::uint32_t> code;
    std::uint32_t enter = 0;                // C function: uint32_t enter(const void* code, Links*)
    std::uint32_t leave = 0;                // regions jump here with the next guest address in w0
    std::array<std::uint32_t, 2> call{};    // the instruction helper and the memory helper
    std::array<std::uint32_t, 2> place{};   // the instruction that calls the C function, for an emulator
};

/// `functions`: addresses of the two helpers. With 0 the call is a `nop`, which an emulator can watch.
[[nodiscard]] Stubs make_stubs(std::uint32_t code_start, std::uint32_t code_words, std::uint32_t ram_size,
                               const std::array<std::uint64_t, 2>& functions);

struct Compiled {
    std::vector<std::uint32_t> code;     // empty: refused
    std::vector<std::uint32_t> entries;  // word where each block of the region is entered
};

/// `position`: word of the code memory where the result will be put, for the jumps to the stubs.
[[nodiscard]] Compiled compile(const std::vector<std::uint8_t>& function, std::size_t blocks, std::uint32_t ram_size,
                               const Stubs& stubs, std::uint32_t position);

}  // namespace regionjit::arm64
