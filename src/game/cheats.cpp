#include "cheats.hpp"

#include <array>
#include <cstddef>

namespace bdu2k5 {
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

std::uint32_t take_module(psprecomp::GuestMemory& memory) {
    const std::uint32_t module = memory.load32(kModule);
    if (module != 0) memory.store32(kModule, 0);
    return module;
}

}  // namespace bdu2k5
