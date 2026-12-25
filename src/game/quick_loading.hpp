#pragma once

#include "psprecomp/guest_memory.hpp"

#include <cstdint>

namespace bomb2k5 {

/// Memory for the added code: reserve it before the game starts, so that the game does not get it.
constexpr std::uint32_t kLoadingMemory = 0x08800500;
constexpr std::uint32_t kLoadingMemorySize = 0x80;

/// The game loads each bank of sounds in nine steps (open, measure, read, close, and a wait after each) and takes
/// one step per picture, so a dozen small files are four seconds of black. With this it takes all the steps that
/// do not have to wait at once. Call it before the game starts. False, and nothing is changed, when the code in
/// memory is not the one expected.
bool install_quick_loading(psprecomp::GuestMemory& memory);

}  // namespace bomb2k5
