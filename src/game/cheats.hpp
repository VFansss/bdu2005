#pragma once

#include "psprecomp/guest_memory.hpp"

#include <cstdint>

namespace bdu2005 {

/// Memory the cheats need: reserve it before the game starts, so that the game does not get it.
constexpr std::uint32_t kCheatMemory = 0x08800200;
constexpr std::uint32_t kCheatMemorySize = 0x100;

/// Prepares the cheats in the loaded executable. They do nothing until asked. False, and nothing is
/// changed, when the code in memory is not the one expected.
bool install_cheats(psprecomp::GuestMemory& memory);

/// Defuses the module the player is working on, through the game's own function for a solved puzzle.
void skip_module(psprecomp::GuestMemory& memory);

}  // namespace bdu2005
