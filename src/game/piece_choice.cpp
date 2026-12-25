#include "piece_choice.hpp"

#include "puzzle_view.hpp"

#include <array>
#include <cstddef>

namespace bomb2k5 {
namespace {

// Addresses of ULUS-10016. The function writes the name of a piece where a0 points, and returns a0.
constexpr std::uint32_t kFind = 0x0881F5A0;
constexpr std::array kFindStart{0x27BDFC80u, 0xE7B4034Cu, 0xE7B60350u, 0xE7B80354u};
constexpr std::uint32_t kChosen = kChoiceMemory + 0x3C;  // a name, 0 for none

constexpr std::uint32_t jump(std::uint32_t target) { return 0x08000000u | (target & 0x0FFFFFFFu) >> 2; }

constexpr std::array kAnswer{
    0x3C080880u,        //       lui  t0, 0x880
    0x8D0905BCu,        //       lw   t1, chosen
    0x11200004u,        //       beq  t1, zero, own
    0x00801025u,        //       move v0, a0
    0xAC890000u,        //       sw   t1, 0(a0)
    0x03E00008u,        //       jr   ra
    0xAD0005BCu,        //       sw   zero, chosen
    kFindStart[0],      // own:  the two instructions replaced by the jump
    jump(kFind + 8),
    kFindStart[1],
};
static_assert(kChosen == 0x088005BC && kAnswer.size() * 4 <= kChosen - kChoiceMemory);

}  // namespace

bool install_piece_choice(psprecomp::GuestMemory& memory) {
    for (std::size_t i = 0; i < kFindStart.size(); ++i)
        if (memory.load32(kFind + static_cast<std::uint32_t>(i) * 4) != kFindStart[i]) return false;
    for (std::size_t i = 0; i < kAnswer.size(); ++i) memory.store32(kChoiceMemory + static_cast<std::uint32_t>(i) * 4, kAnswer[i]);
    memory.store32(kChosen, 0);
    memory.store32(kFind, jump(kChoiceMemory));
    memory.store32(kFind + 4, 0);
    return true;
}

void choose_piece(psprecomp::GuestMemory& memory, std::uint32_t piece) {
    if (memory.load32(kFind) != jump(kChoiceMemory)) return;
    const std::uint32_t node = is_pointer(piece) ? memory.load32(piece + kNode) : 0;
    memory.store32(kChosen, is_pointer(node) ? memory.load32(node + kNodeName) : 0);
}

}  // namespace bomb2k5
