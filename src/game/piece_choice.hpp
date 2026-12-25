#pragma once

#include "psprecomp/guest_memory.hpp"

#include <cstdint>

namespace bomb2k5 {

/// Memory for the added code: reserve it before the game starts, so that the game does not get it.
constexpr std::uint32_t kChoiceMemory = 0x08800580;
constexpr std::uint32_t kChoiceMemorySize = 0x40;

/// When a direction is pressed, Train, Mirrors and Balls ask one function of the game which piece lies that way.
/// With this it can answer with a piece chosen here, so a finger moves the cursor to any piece with one press, and
/// the game itself moves the light and plays the sound. Call it before the game starts. False, and nothing is
/// changed, when the code in memory is not the one expected.
bool install_piece_choice(psprecomp::GuestMemory& memory);

/// The answer to the next question only. 0: the game's own again.
void choose_piece(psprecomp::GuestMemory& memory, std::uint32_t piece);

}  // namespace bomb2k5
