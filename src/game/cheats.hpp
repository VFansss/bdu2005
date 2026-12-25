#pragma once

#include "psprecomp/guest_memory.hpp"

#include <cstdint>

namespace bomb2k5 {

/// Memory the cheats need: reserve it before the game starts, so that the game does not get it.
constexpr std::uint32_t kCheatMemory = 0x08800200;
constexpr std::uint32_t kCheatMemorySize = 0x100;

/// Prepares the cheats in the loaded executable. They do nothing until asked. False, and nothing is
/// changed, when the code in memory is not the one expected.
bool install_cheats(psprecomp::GuestMemory& memory);

/// Defuses the module the player is working on, through the game's own function for a solved puzzle.
void skip_module(psprecomp::GuestMemory& memory);

/// Opens every bomb and mode in the profiles that the game holds in memory. Call it at every frame: a new
/// profile starts closed. The game saves what it finds there, so only with the saves of debug mode.
void open_everything(psprecomp::GuestMemory& memory);

/// The module that the game has updated since the last call, 0 for none.
std::uint32_t take_module(psprecomp::GuestMemory& memory);

}  // namespace bomb2k5
