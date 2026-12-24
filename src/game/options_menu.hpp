#pragma once

#include "psprecomp/guest_memory.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bdu2005 {

/// Memory for the texts of our entries: reserve it before the game starts, so that the game does not get it.
constexpr std::uint32_t kOptionsMemory = 0x08800300;
constexpr std::uint32_t kOptionsMemorySize = 0x200;

/// Adds entries to the game's own OPTIONS menu, below AUDIO and HIGH SCORES: Cross moves each to its next
/// value. The game draws them and moves the selection; this class only edits its list of entries.
class OptionsMenu {
public:
    static constexpr std::size_t kMaxRows = 8;

    struct Row {
        std::string text;
        bool selectable = true;  // false: a second line for the row above
    };
    struct Change {
        std::size_t row = 0;
        int by = 0;  // -1: left; 1: right or Cross
    };

    /// Call once before every frame. Hides from the game the buttons meant for our rows. Returns the row
    /// that the player changed, if any. The number of rows must not change.
    std::optional<Change> update(psprecomp::GuestMemory& memory, std::uint32_t& buttons, const std::vector<Row>& rows);

private:
    bool find_menu(const psprecomp::GuestMemory& memory);
    void write_texts(psprecomp::GuestMemory& memory, const std::vector<Row>& rows);

    std::uint32_t menu_ = 0;     // the game's menu object, once found
    std::uint32_t scan_ = 0;     // where the search goes on at the next frame
    std::uint32_t before_ = 0;   // buttons of the previous frame
    std::uint32_t ignored_ = 0;  // buttons to hide until they are released
    std::array<std::string, kMaxRows> written_;
};

}  // namespace bdu2005
