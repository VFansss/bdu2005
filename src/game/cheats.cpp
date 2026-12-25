#include "cheats.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace bomb2k5 {
namespace {

// Addresses of ULUS-10016. Both functions get the module (a "BSComponentObject") in a0.
constexpr std::uint32_t kUpdateModule = 0x0881FABC;    // called at every frame for the module on screen
constexpr std::uint32_t kCompleteModule = 0x0881B450;  // called when a puzzle is solved
constexpr std::uint32_t kRequest = kCheatMemory + 0xF0;
constexpr std::uint32_t kModule = kCheatMemory + 0xF4;

constexpr std::uint32_t jump(std::uint32_t target, bool link) {
    return (link ? 0x0C000000u : 0x08000000u) | (target & 0x0FFFFFFFu) >> 2;
}

constexpr std::array kUpdateStart{0x27BDFF90u, 0xAFB00044u};    // addiu sp,-112 / sw s0,68(sp)
constexpr std::array kCompleteStart{0x27BDFF90u, 0xAFB00054u};  // addiu sp,-112 / sw s0,84(sp)

constexpr std::array kDetour{
    0x3C080880u,                    // lui   t0, 0x0880
    0xAD0402F4u,                    // sw    a0, 0x2F4(t0)     the module on screen
    0x8D0902F0u,                    // lw    t1, 0x2F0(t0)     the request
    0x1120000Au,                    // beq   t1, zero, normal
    0x00000000u,                    // nop
    0xAD0002F0u,                    // sw    zero, 0x2F0(t0)
    0x27BDFFF0u,                    // addiu sp, sp, -16
    0xAFBF0000u,                    // sw    ra, 0(sp)
    0xAFA40004u,                    // sw    a0, 4(sp)
    jump(kCompleteModule, true),    // jal   complete
    0x00000000u,                    // nop
    0x8FA40004u,                    // lw    a0, 4(sp)
    0x8FBF0000u,                    // lw    ra, 0(sp)
    0x27BD0010u,                    // addiu sp, sp, 16
    kUpdateStart[0],                // normal: the two instructions replaced by the jump
    jump(kUpdateModule + 8, false),
    kUpdateStart[1],
};
static_assert(kRequest == 0x088002F0 && kModule == 0x088002F4 && kDetour.size() * 4 < kRequest - kCheatMemory);

// The object that holds the profiles: a pointer to it, its class, and its pointers to the three tables of values.
constexpr std::uint32_t kProfiles = 0x0897EA8C;
constexpr std::uint32_t kProfilesClass = 0x08986330;  // at +0x20
constexpr std::uint32_t kFirstTable = 0x2C;

/// How the game makes a number of a name, here already in lower case. See docs/SAVEDATA.md.
constexpr std::uint32_t name_hash(std::string_view name) {
    std::uint32_t value = 0;
    for (const char c : name) value = value * 0x183 + static_cast<std::uint8_t>(c);
    return value;
}

// The first values of a profile, in their order: 1 means open.
constexpr std::array kLocks{
    name_hash("_arcade_easy"), name_hash("_arcade_medium"), name_hash("_arcade_hard"), name_hash("_endarcade"),
    name_hash("_story02"), name_hash("_story03"), name_hash("_story04"), name_hash("_story05"), name_hash("_story06"),
    name_hash("_story07"), name_hash("_story08"), name_hash("_story09"), name_hash("_story10"), name_hash("_endstory"),
};
static_assert(kLocks.front() == 0x91DAE346 && kLocks.back() == 0xE151D695);

bool is_heap(std::uint32_t address) { return address >= 0x08800000 && address < 0x09FFF000 && address % 4 == 0; }

template <std::size_t N>
bool matches(const psprecomp::GuestMemory& memory, std::uint32_t address, const std::array<std::uint32_t, N>& code) {
    for (std::size_t i = 0; i < N; ++i)
        if (memory.load32(address + static_cast<std::uint32_t>(i) * 4) != code[i]) return false;
    return true;
}

}  // namespace

bool install_cheats(psprecomp::GuestMemory& memory) {
    if (!matches(memory, kUpdateModule, kUpdateStart) || !matches(memory, kCompleteModule, kCompleteStart)) return false;
    for (std::size_t i = 0; i < kDetour.size(); ++i)
        memory.store32(kCheatMemory + static_cast<std::uint32_t>(i) * 4, kDetour[i]);
    memory.store32(kRequest, 0);
    memory.store32(kModule, 0);
    memory.store32(kUpdateModule, jump(kCheatMemory, false));
    memory.store32(kUpdateModule + 4, 0);
    return true;
}

void skip_module(psprecomp::GuestMemory& memory) { memory.store32(kRequest, 1); }

void open_everything(psprecomp::GuestMemory& memory) {
    const std::uint32_t profiles = memory.load32(kProfiles);
    if (!is_heap(profiles) || memory.load32(profiles + 0x20) != kProfilesClass) return;  // not made yet
    for (std::uint32_t profile = 0; profile < 3; ++profile) {
        const std::uint32_t table = memory.load32(profiles + kFirstTable + profile * 4);
        if (!is_heap(table)) continue;
        for (std::size_t i = 0; i < kLocks.size(); ++i) {
            const std::uint32_t entry = table + static_cast<std::uint32_t>(i) * 8;
            if (memory.load32(entry) == kLocks[i] && memory.load32(entry + 4) == 0) memory.store32(entry + 4, 1);
        }
    }
}

std::uint32_t take_module(psprecomp::GuestMemory& memory) {
    const std::uint32_t module = memory.load32(kModule);
    if (module != 0) memory.store32(kModule, 0);
    return module;
}

}  // namespace bomb2k5
