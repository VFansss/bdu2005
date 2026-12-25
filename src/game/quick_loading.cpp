#include "quick_loading.hpp"

#include <array>
#include <cstddef>

namespace bomb2k5 {
namespace {

// Addresses of ULUS-10016. kStep gets the bank in a0, moves its state at +0x120 on, and returns the new one:
// 0 nothing to do, 2 to 10 the steps in their order, 0x15 and more a failure.
constexpr std::uint32_t kStep = 0x08874DBC;
constexpr std::array kStepStart{0x27BDFFB0u, 0xAFB10038u, 0x8C910120u, 0x34050002u};
constexpr std::array kCalls{0x08868888u, 0x089414C0u};  // the only two

constexpr std::uint32_t call(std::uint32_t target) { return 0x0C000000u | (target & 0x0FFFFFFFu) >> 2; }

constexpr std::array kAllSteps{
    0x27BDFFF0u,  //        addiu sp, sp, -16
    0xAFBF0000u,  //        sw    ra, 0(sp)
    0xAFA40004u,  //        sw    a0, 4(sp)
    0x8C880120u,  // again: lw    t0, 0x120(a0)
    0xAFA80008u,  //        sw    t0, 8(sp)
    call(kStep),  //        jal   step
    0x00000000u,  //        nop
    0x8FA80008u,  //        lw    t0, 8(sp)
    0x8FA40004u,  //        lw    a0, 4(sp)
    0x10480005u,  //        beq   v0, t0, end      it waits for the file
    0x00000000u,  //        nop
    0x10400003u,  //        beq   v0, zero, end    finished
    0x2C49000Bu,  //        sltiu t1, v0, 11
    0x1520FFF5u,  //        bne   t1, zero, again  not a failure
    0x00000000u,  //        nop
    0x8FBF0000u,  // end:   lw    ra, 0(sp)
    0x03E00008u,  //        jr    ra
    0x27BD0010u,  //        addiu sp, sp, 16
};
static_assert(kAllSteps.size() * 4 <= kLoadingMemorySize);

}  // namespace

bool install_quick_loading(psprecomp::GuestMemory& memory) {
    for (std::size_t i = 0; i < kStepStart.size(); ++i)
        if (memory.load32(kStep + static_cast<std::uint32_t>(i) * 4) != kStepStart[i]) return false;
    for (const std::uint32_t at : kCalls)
        if (memory.load32(at) != call(kStep)) return false;
    for (std::size_t i = 0; i < kAllSteps.size(); ++i)
        memory.store32(kLoadingMemory + static_cast<std::uint32_t>(i) * 4, kAllSteps[i]);
    for (const std::uint32_t at : kCalls) memory.store32(at, call(kLoadingMemory));
    return true;
}

}  // namespace bomb2k5
