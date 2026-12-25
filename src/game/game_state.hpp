#pragma once

#include "psprecomp/guest_memory.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace bomb2k5 {

/// The menu object of the game, which lives in its heap for as long as the menus do. Pauses, briefings and results
/// are menus too.
class MenuFinder {
public:
    /// The address of the data of the open menu, or 0 while the object is unknown. Looks at a slice of the heap per
    /// call: all of it would take too long.
    std::uint32_t data(const psprecomp::GuestMemory& memory);

private:
    std::uint32_t menu_ = 0;
    std::uint32_t scan_ = 0;  // where the search goes on
};

/// The data of the open menu. Its name comes first, and is 0 when none is open. Names are hashes.
namespace menu {
constexpr std::uint32_t kProfileMenu = 0xF647CF26;  // SELECT PROFILE
constexpr std::uint32_t kEntryLimit = 0x28;
constexpr std::uint32_t kList = 0x7C64, kListCount = 0x7D20, kEntryCount = 0x7D24, kSelected = 0x7D3C;
constexpr std::uint32_t kVolumeMenu = 0x344B979C, kVolume = 0x7D4C;  // the name of the menu, and a float from 0 to 1
// An entry. Each value that moves is: from, to, progress, speed, moving. In screen heights from the anchor.
constexpr std::uint32_t kFlags = 0x0, kAnchor = 0x4;
constexpr std::uint32_t kName = 0x8, kX = 0x10, kY = 0x24, kVisibility = 0xC4, kVisibilitySpeed = 0xD0, kText = 0x13C, kAlign = 0x140, kUp = 0x168, kDown = 0x16C, kLinkLeft = 0x170, kLinkRight = 0x174;
constexpr std::uint32_t kOpen = 0x2;  // of the flags: the entry can be chosen
constexpr std::uint32_t kAtLeft = 1, kAtRight = 2, kAtTop = 4, kAtBottom = 8;  // of the anchor; none: the centre
constexpr std::uint32_t kAlignLeft = 1, kAlignCentre = 2, kAlignRight = 4;
}  // namespace menu

/// An entry that the player can see, in pixels of 480x272.
struct MenuEntry {
    std::uint32_t name;
    std::uint32_t up, down, left, right;  // the names of the entries where the buttons go; all 0: a text
    float x, y;              // where the text begins, ends or has its middle: see `align`
    std::uint32_t align;
    bool open;               // not grey
};
std::vector<MenuEntry> read_menu(const psprecomp::GuestMemory& memory, std::uint32_t data);
/// The entries are appearing or going away: the menu does not listen.
bool menu_is_fading(const psprecomp::GuestMemory& memory, std::uint32_t data);
/// The name of the selected entry, 0 for none.
std::uint32_t selected_entry(const psprecomp::GuestMemory& memory, std::uint32_t data);

/// The entry of SELECT PROFILE with the only profile there is, 0 when there are none or more.
std::uint32_t only_profile(const psprecomp::GuestMemory& memory);

/// What is on the screen, apart from the puzzles.
class GameState {
public:
    enum class Place {
        kOther,  // loading, movies, a puzzle: nothing to choose
        kMenu,
        kBomb,   // the bomb from outside, where the player chooses a module
        kScene,  // drawn by the game while it plays; Start skips it
    };
    Place update(const psprecomp::GuestMemory& memory);
    /// Of the open menu, for read_menu. Only in kMenu.
    [[nodiscard]] std::uint32_t menu() const { return menu_; }

private:
    MenuFinder finder_;
    std::uint32_t menu_ = 0;
    std::uint32_t objects_ = 0;  // the game's table with the first object of each class
    std::uint32_t scan_ = 0;
};

}  // namespace bomb2k5
