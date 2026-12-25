#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace bomb2k5 {

/// A minigame is known by the first word of its object: the table of functions of its class. In ULUS-10016 the
/// tables of the nineteen classes stand in a row, in this order.
constexpr std::uint32_t kMinigameTables = 0x08986C30;
constexpr std::uint32_t kMinigameTableSize = 0x158;
/// The names of the classes in the game, without "BS" and "GameObject". config/controls.json uses them too.
constexpr std::array<std::string_view, 19> kMinigames{
    "Mirror", "Ball",        "NodeGraph",  "Robot",       "Wires", "Train",      "DetonatorRods",   "FollowSequence", "Pulley", "MatchingPairs",
    "Mole",   "Jigsaw",      "Deflections", "MovingCups", "Connections", "Pulse", "Difference", "MazeChaseFollow", "Hex"};

constexpr std::uint32_t minigame_table(std::size_t index) { return kMinigameTables + static_cast<std::uint32_t>(index) * kMinigameTableSize; }

/// Empty when `table` belongs to no minigame.
constexpr std::string_view minigame_name(std::uint32_t table) {
    for (std::size_t i = 0; i < kMinigames.size(); ++i)
        if (table == minigame_table(i)) return kMinigames[i];
    return {};
}

}  // namespace bomb2k5
