#include "game_state.hpp"

#include <algorithm>
#include <bit>
#include <iterator>

namespace bomb2k5 {
namespace {

using psprecomp::GuestMemory;

// ULUS-10016.
constexpr std::uint32_t kHeapStart = 0x08C00000, kHeapEnd = 0x08F00000, kScanStep = 0x10000;
constexpr std::uint32_t kClassAt = 0x20, kDataAt = 0x24;  // in every object
constexpr std::uint32_t kMenuClass = 0x089864D0;

// The table of objects comes after these words, and has a place for each class.
constexpr std::uint32_t kObjectsMark[] = {0x41738A68, 0x773BBCDE, 0x783359B2};
constexpr std::uint32_t kBombAt = 0x48, kBombClass = 0x08986918;    // BSBombObject
constexpr std::uint32_t kSceneAt = 0xAC, kSceneClass = 0x0898A6E4;  // CoreCutSceneObject

bool in_ram(std::uint32_t address) { return address >= 0x08800000 && address < 0x09FF0000 && address % 4 == 0; }

float load_float(const GuestMemory& memory, std::uint32_t address) { return std::bit_cast<float>(memory.load32(address)); }

bool is_objects(const GuestMemory& memory, std::uint32_t at) {
    return memory.load32(at) == kObjectsMark[0] && memory.load32(at + 4) == kObjectsMark[1] && memory.load32(at + 8) == kObjectsMark[2];
}

bool exists(const GuestMemory& memory, std::uint32_t place, std::uint32_t wanted) {
    const std::uint32_t object = memory.load32(place);
    return in_ram(object) && memory.load32(object + kClassAt) == wanted;
}

/// Calls `found` with every address of the next slice of the heap.
template <typename Found>
void scan(std::uint32_t& next, Found found) {
    if (next < kHeapStart || next >= kHeapEnd) next = kHeapStart;
    for (const std::uint32_t end = next + kScanStep; next < end; next += 4) found(next);
}

}  // namespace

std::uint32_t MenuFinder::data(const GuestMemory& memory) {
    if (menu_ == 0 || memory.load32(menu_ + kClassAt) != kMenuClass) {
        menu_ = 0;
        scan(scan_, [&](std::uint32_t at) {
            if (memory.load32(at) == kMenuClass && in_ram(memory.load32(at + kDataAt - kClassAt))) menu_ = at - kClassAt;
        });
    }
    const std::uint32_t data = menu_ != 0 ? memory.load32(menu_ + kDataAt) : 0;
    return in_ram(data) ? data : 0;
}

std::vector<MenuEntry> read_menu(const GuestMemory& memory, std::uint32_t data) {
    std::vector<MenuEntry> entries;
    const std::uint32_t count = std::min(memory.load32(data + menu::kListCount), menu::kEntryLimit);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t at = memory.load32(data + menu::kList + i * 4);
        if (!in_ram(at) || !(load_float(memory, at + menu::kVisibility) > 0.5F)) continue;
        const std::uint32_t anchor = memory.load32(at + menu::kAnchor);
        const float from_x = (anchor & menu::kAtLeft) != 0 ? 0 : (anchor & menu::kAtRight) != 0 ? 480 : 240;
        const float from_y = (anchor & menu::kAtTop) != 0 ? 0 : (anchor & menu::kAtBottom) != 0 ? 272 : 136;
        entries.push_back({memory.load32(at + menu::kName), memory.load32(at + menu::kUp), memory.load32(at + menu::kDown),
                           memory.load32(at + menu::kLinkLeft), memory.load32(at + menu::kLinkRight),
                           from_x + 272 * load_float(memory, at + menu::kX), from_y + 272 * load_float(memory, at + menu::kY),
                           memory.load32(at + menu::kAlign), (memory.load32(at + menu::kFlags) & menu::kOpen) != 0});
    }
    return entries;
}

bool menu_is_fading(const GuestMemory& memory, std::uint32_t data) {
    const std::uint32_t count = std::min(memory.load32(data + menu::kListCount), menu::kEntryLimit);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t at = memory.load32(data + menu::kList + i * 4);
        if (!in_ram(at)) continue;
        if ((memory.load32(at + menu::kUp) | memory.load32(at + menu::kDown) | memory.load32(at + menu::kLinkLeft) | memory.load32(at + menu::kLinkRight)) == 0) continue;  // a text, may blink
        if (load_float(memory, at + menu::kVisibilitySpeed) != 0) return true;
    }
    return false;
}

std::uint32_t selected_entry(const GuestMemory& memory, std::uint32_t data) {
    const std::uint32_t selected = memory.load32(data + menu::kSelected);
    if (selected >= std::min(memory.load32(data + menu::kListCount), menu::kEntryLimit)) return 0;
    const std::uint32_t at = memory.load32(data + menu::kList + selected * 4);
    return in_ram(at) ? memory.load32(at + menu::kName) : 0;
}

std::uint32_t only_profile(const GuestMemory& memory) {
    // The object that holds the profiles, with their names: docs/SAVEDATA.md. The entries of the menu are in their order.
    constexpr std::uint32_t kProfiles = 0x0897EA8C, kProfilesClass = 0x08986330, kNames = 0x5C, kNameSize = 0x100;
    constexpr std::uint32_t kEntries[] = {0x72E90C92, 0x72E90C93, 0x72E90C94};
    constexpr std::uint32_t kEmpty[] = {0x706D655F, 0x6C737974};  // "_emptyslot"
    const std::uint32_t profiles = memory.load32(kProfiles);
    if (!in_ram(profiles) || memory.load32(profiles + kClassAt) != kProfilesClass) return 0;
    std::uint32_t found = 0;
    for (std::uint32_t i = 0; i < std::size(kEntries); ++i) {
        const std::uint32_t name = profiles + kNames + i * kNameSize;
        if (memory.load8(name) == 0 || (memory.load32(name) == kEmpty[0] && memory.load32(name + 4) == kEmpty[1])) continue;
        if (found != 0) return 0;
        found = kEntries[i];
    }
    return found;
}

GameState::Place GameState::update(const GuestMemory& memory) {
    if (objects_ == 0 || !is_objects(memory, objects_)) {
        objects_ = 0;
        scan(scan_, [&](std::uint32_t at) {
            if (memory.load32(at) == kObjectsMark[0] && is_objects(memory, at)) objects_ = at;
        });
    }
    menu_ = finder_.data(memory);
    if (menu_ != 0 && memory.load32(menu_) != 0) return Place::kMenu;
    if (objects_ == 0) return Place::kOther;
    if (exists(memory, objects_ + kSceneAt, kSceneClass)) return Place::kScene;
    return exists(memory, objects_ + kBombAt, kBombClass) ? Place::kBomb : Place::kOther;
}

}  // namespace bomb2k5
