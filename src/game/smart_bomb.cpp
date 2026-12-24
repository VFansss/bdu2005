#include "smart_bomb.hpp"

#include "psprecomp/runtime.hpp"

#include <cstdint>
#include <iostream>
#include <memory>
#include <string>

namespace bdu2005 {
namespace {

using Runtime = psprecomp::Runtime;
using Ctx = psprecomp::AllegrexContext;

constexpr std::uint32_t kWlanOff = 0;
constexpr std::uint32_t kDisplayModeLcd = 0;

void finish(Ctx& ctx, std::uint32_t result) {
    ctx.set_gpr(2, result);
    ctx.pc = ctx.gpr[31];
}

void store(Runtime& rt, std::uint32_t address, std::uint32_t value) {
    if (address != 0) rt.memory().store32(address, value);
}

// Every PRX on this disc is a Sony library that the host already emulates (sceAtrac3plus, sceMpeg,
// sceNet...). Some are plain ELF files, which the host would take for the game's own code and stop at.
void install_modules(Runtime& rt) {
    const char* library = "ModuleMgrForUser";
    auto next_id = std::make_shared<std::uint32_t>(0x7000);
    rt.register_hle(library, 0x977DE386, [next_id](Runtime& r, Ctx& ctx) {  // sceKernelLoadModule
        std::cerr << "[module] emulated: " << r.memory().read_c_string(ctx.gpr[4], 128) << '\n';
        finish(ctx, (*next_id)++);
    });
    const auto start_stop = [](Runtime& r, Ctx& ctx) {  // (id, args size, args, status, option)
        store(r, ctx.gpr[7], 0);
        finish(ctx, ctx.gpr[4]);
    };
    rt.register_hle(library, 0x50F0C1EC, start_stop);                                          // sceKernelStartModule
    rt.register_hle(library, 0xD1FF982A, start_stop);                                          // sceKernelStopModule
    rt.register_hle(library, 0x2E0911AA, [](Runtime&, Ctx& ctx) { finish(ctx, ctx.gpr[4]); });  // sceKernelUnloadModule
}

}  // namespace

void install_smart_bomb(Runtime& rt) {
    install_modules(rt);

    // sceDisplayGetMode(mode*, width*, height*)
    rt.register_hle("sceDisplay", 0xDEA197D4, [](Runtime& r, Ctx& ctx) {
        store(r, ctx.gpr[4], kDisplayModeLcd);
        store(r, ctx.gpr[5], 480);
        store(r, ctx.gpr[6], 272);
        finish(ctx, 0);
    });
    // sceKernelSysClock2USec(clock*, seconds*, microseconds*): without `seconds`, all goes in microseconds
    rt.register_hle("ThreadManForUser", 0xBA6B92E2, [](Runtime& r, Ctx& ctx) {
        const std::uint64_t us = r.memory().load32(ctx.gpr[4]) |
                                 static_cast<std::uint64_t>(r.memory().load32(ctx.gpr[4] + 4)) << 32;
        store(r, ctx.gpr[5], static_cast<std::uint32_t>(us / 1'000'000));
        store(r, ctx.gpr[6], static_cast<std::uint32_t>(ctx.gpr[5] != 0 ? us % 1'000'000 : us));
        finish(ctx, 0);
    });
    // sceWlanGetSwitchState: the wireless switch is off, so the game offers no ad hoc play
    rt.register_hle("sceWlanDrv", 0xD7763699, [](Runtime&, Ctx& ctx) { finish(ctx, kWlanOff); });
}

}  // namespace bdu2005
