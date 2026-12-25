#include "bomb_seed.hpp"

#include <random>
#include <utility>

namespace bomb2k5 {
namespace {

using Runtime = psprecomp::Runtime;
using Ctx = psprecomp::AllegrexContext;

// ULUS-10016. Every random number comes from kNext, through kAny and one of three helpers.
constexpr std::uint32_t kNext = 0x0886ECB8;
constexpr std::uint32_t kAny = 0x0886C444;
// The script of each bomb begins with one of these two commands.
constexpr std::uint32_t kStoryMode = 0x08816710;
constexpr std::uint32_t kArcadeMode = 0x08816290;
constexpr std::pair<std::uint32_t, std::uint32_t> kExpected[] = {
    {kNext, 0x27BDFFF0}, {kNext + 4, 0x3C040898}, {kAny, 0x27BDFFF0}, {kAny + 4, 0xAFBF0000},
    {kStoryMode, 0x8C8420A0}, {kStoryMode + 4, 0x34020001}, {kArcadeMode, 0x8C8420A0}, {kArcadeMode + 4, 0x34020001},
};

// Where each helper calls kAny from, and where it keeps its own return address in its 16 bytes of stack.
struct Helper {
    std::uint32_t after_call;
    std::uint32_t return_at;
};
constexpr Helper kHelpers[] = {{0x0886C47C, 8}, {0x0886C4B8, 4}, {0x0886C4F0, 8}, {0x0886C538, 4}};
constexpr std::uint32_t kPuzzlesStart = 0x08813000;  // the code of the bombs and of their modules
constexpr std::uint32_t kPuzzlesEnd = 0x08860000;

std::optional<std::uint32_t> g_fixed;
std::optional<std::uint32_t> g_seed;
int g_bombs = 0;
std::mt19937 g_numbers;

bool asked_by_puzzle(const psprecomp::GuestMemory& memory, std::uint32_t stack) {
    const std::uint32_t after_call = memory.load32(stack);
    for (const auto& helper : kHelpers) {
        if (helper.after_call != after_call) continue;
        const std::uint32_t caller = memory.load32(stack + 16 + helper.return_at);
        return caller >= kPuzzlesStart && caller < kPuzzlesEnd;
    }
    return false;
}

void next_number(Runtime& rt, Ctx& ctx) {
    if (g_seed && asked_by_puzzle(rt.memory(), ctx.gpr[29])) {
        ctx.set_gpr(2, static_cast<std::uint32_t>(g_numbers()) >> 1);  // 31 bits, like the game's
        ctx.pc = ctx.gpr[31];
        return;
    }
    ctx.set_gpr(29, ctx.gpr[29] - 16);  // the two instructions under this function, then the game's own code
    ctx.set_gpr(4, 0x08980000);
    ctx.pc = kNext + 8;
}

void start_bomb(Runtime& rt, Ctx& ctx) {
    // At most six digits, so that a person can type it again.
    g_seed = g_fixed ? *g_fixed : std::random_device{}() % 999'999 + 1;
    g_numbers.seed(*g_seed);
    ++g_bombs;
    ctx.set_gpr(4, rt.memory().load32(ctx.gpr[4] + 0x20A0));  // the instruction under this function
    ctx.pc += 4;
}

}  // namespace

bool install_bomb_seed(Runtime& runtime, std::optional<std::uint32_t> fixed) {
    g_fixed = fixed;
    g_seed.reset();
    g_bombs = 0;
    for (const auto& [address, code] : kExpected)
        if (runtime.memory().load32(address) != code) return false;
    runtime.register_function(kNext, &next_number, "bomb_seed:next");
    runtime.register_function(kStoryMode, &start_bomb, "bomb_seed:story");
    runtime.register_function(kArcadeMode, &start_bomb, "bomb_seed:arcade");
    return true;
}

std::optional<std::uint32_t> bomb_seed() { return g_seed; }
int bombs_started() { return g_bombs; }

}  // namespace bomb2k5
