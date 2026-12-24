#pragma once

#include "psprecomp/runtime.hpp"

#include <cstdint>
#include <optional>

namespace bdu2005 {

/// Gives the puzzles random numbers of their own, which start again from a known seed at every bomb: the same
/// seed is the same bomb. In the game they share one generator with the sparks of the menus, so a bomb would
/// depend on how long the menus stayed open. The rest of the game keeps that generator.
/// `fixed`: the seed of every bomb; without it each bomb gets a new one.
/// Call before the game runs. False, and nothing changes, when the code is not the one expected.
bool install_bomb_seed(psprecomp::Runtime& runtime, std::optional<std::uint32_t> fixed);

/// The seed of the current or last bomb.
[[nodiscard]] std::optional<std::uint32_t> bomb_seed();
/// How many bombs have started: it tells when to look at the seed again.
[[nodiscard]] int bombs_started();

}  // namespace bdu2005
