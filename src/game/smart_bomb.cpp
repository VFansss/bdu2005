#include "smart_bomb.hpp"

#include "psprecomp/runtime.hpp"

#include <cstdint>
#include <iostream>
#include <memory>
#include <set>
#include <unordered_map>
#include <string>
#include <string_view>

namespace bdu2005 {
namespace {

using Runtime = psprecomp::Runtime;
using Ctx = psprecomp::AllegrexContext;

constexpr std::uint32_t kWlanOff = 0;
constexpr std::uint32_t kDisplayModeLcd = 0;
constexpr std::uint32_t kErrorNoAsync = 0x8002032A;

constexpr std::uint32_t kIoClose = 0x810C4BC3;
constexpr std::uint32_t kIoRead = 0x6A638D83;
constexpr std::uint32_t kIoReadAsync = 0xA0B5A7C2;
constexpr std::uint32_t kIoWaitAsync = 0xE23EEC33;
constexpr std::uint32_t kIoPollAsync = 0x3251EA56;

std::set<std::uint32_t> g_reading;  // files with an asynchronous read whose result was not collected yet

struct SlowRead {
    std::uint32_t file;
    std::uint32_t return_address;
};
std::unordered_map<std::uint32_t, SlowRead> g_slow_reads;  // by stack pointer, which tells threads apart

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

// sceIoDevctl(device, command, in, in size, out, out size): the questions about the Memory Stick.
// Without an answer the game says that none is inserted, and cannot save.
void install_memory_stick(Runtime& rt) {
    rt.register_hle("IoFileMgrForUser", 0x54F5FB11, [](Runtime& r, Ctx& ctx) {
        auto& memory = r.memory();
        const std::uint32_t in = ctx.gpr[6];
        const std::uint32_t out = ctx.gpr[8];
        switch (ctx.gpr[5]) {
            case 0x02025801: store(r, out, 4); break;  // driver state: 4 = ready
            case 0x02025806: store(r, out, 1); break;  // inserted
            case 0x02425823: store(r, out, 1); break;  // file system mounted
            case 0x02425818:                           // free space: `in` points to the address of the answer
                if (in != 0) {
                    const std::uint32_t info = memory.load32(in);
                    constexpr std::uint32_t kClusters = 0x8000;  // of 64 sectors of 512 bytes: 1 GB
                    const std::uint32_t values[] = {kClusters, kClusters, kClusters, 512, 64};
                    for (std::uint32_t i = 0; info != 0 && i < 5; ++i) memory.store32(info + i * 4, values[i]);
                }
                break;
            default: break;
        }
        finish(ctx, 0);
    });
}

// The game waits for the next frame by asking the time in a loop. Guest time stands still at the end
// of a host frame, so the loop would burn the whole time budget of that frame, every other frame.
// After a few questions in a row the thread sleeps instead: idle guest time costs nothing.
void install_clock(Runtime& rt) {
    constexpr std::uint64_t kSameLoopUs = 50;
    constexpr int kQuestions = 8;
    constexpr std::uint32_t kSleepUs = 100;
    auto last = std::make_shared<std::uint64_t>(0);
    auto count = std::make_shared<int>(0);
    rt.register_hle("ThreadManForUser", 0xDB738F35, [last, count](Runtime& r, Ctx& ctx) {  // sceKernelGetSystemTime
        const std::uint32_t out = ctx.gpr[4];
        const std::uint32_t caller = ctx.gpr[31];
        r.invoke_import("ThreadManForUser", 0x82BC5777, ctx);  // sceKernelGetSystemTimeWide
        const std::uint64_t now = ctx.gpr[2] | static_cast<std::uint64_t>(ctx.gpr[3]) << 32;
        store(r, out, static_cast<std::uint32_t>(now));
        store(r, out != 0 ? out + 4 : 0, static_cast<std::uint32_t>(now >> 32));
        *count = now - *last <= kSameLoopUs ? *count + 1 : 0;
        *last = now;
        ctx.pc = caller;
        if (*count < kQuestions) {
            finish(ctx, 0);
            return;
        }
        *count = 0;
        ctx.set_gpr(4, kSleepUs);
        r.invoke_import("ThreadManForUser", 0xCEADEB47, ctx);  // sceKernelDelayThread, which also returns 0
    });
}

// The game stops the music thread, then loads the next scene over the memory that thread still uses. A UMD
// drive leaves it seconds to finish; an instant read leaves none, and the thread crashes on freed memory.
// So the caller first sleeps as long as a drive of 8 MB/s would need (the UMD: about 1.4), then its call
// is made again from the start and reads. True: the caller is now asleep.
bool sleep_before_read(Runtime& rt, Ctx& ctx) {
    constexpr std::uint32_t kBytesPerUs = 8;
    constexpr std::uint32_t kSeekUs = 100;
    const std::uint32_t stack = ctx.gpr[29];
    if (const auto it = g_slow_reads.find(stack); it != g_slow_reads.end()) {
        ctx.set_gpr(4, it->second.file);
        ctx.set_gpr(31, it->second.return_address);
        g_slow_reads.erase(it);
        return false;
    }
    g_slow_reads[stack] = {ctx.gpr[4], ctx.gpr[31]};
    ctx.set_gpr(4, kSeekUs + ctx.gpr[6] / kBytesPerUs);
    ctx.set_gpr(31, ctx.pc);  // wake up on this same call
    rt.invoke_import("ThreadManForUser", 0xCEADEB47, ctx);  // sceKernelDelayThread
    return true;
}

// The name of the PSP's owner, and the system keyboard that the game opens to name a new profile. There is
// no keyboard to show yet: it closes by itself, keeping the text it was given or else the owner's name.
void install_player_name(Runtime& rt) {
    static constexpr std::string_view kName = "Player";
    // sceUtilityGetSystemParamString(id, out, size)
    rt.register_hle("sceUtility", 0x34B78343, [](Runtime& r, Ctx& ctx) {
        constexpr std::uint32_t kNickname = 1;
        constexpr std::uint32_t kErrorNoParam = 0x80110103;
        constexpr std::uint32_t kErrorTooLong = 0x80110102;
        const std::uint32_t out = ctx.gpr[5];
        if (ctx.gpr[4] != kNickname || out == 0) return finish(ctx, kErrorNoParam);
        if (ctx.gpr[6] <= kName.size()) return finish(ctx, kErrorTooLong);
        for (std::uint32_t i = 0; i <= kName.size(); ++i)
            r.memory().store8(out + i, i < kName.size() ? static_cast<std::uint8_t>(kName[i]) : 0);
        finish(ctx, 0);
    });

    enum Status : std::uint32_t { kNone, kStarting, kVisible, kDone, kClosing };
    auto status = std::make_shared<std::uint32_t>(kNone);
    rt.register_hle("sceUtility", 0xF6269B82, [status](Runtime& r, Ctx& ctx) {  // sceUtilityOskInitStart(params)
        auto& memory = r.memory();
        const std::uint32_t params = ctx.gpr[4];
        const std::uint32_t field = memory.load32(params + 0x34);
        const std::uint32_t given = memory.load32(field + 0x20);
        const std::uint32_t size = memory.load32(field + 0x24);  // in characters, with the final zero
        const std::uint32_t out = memory.load32(field + 0x28);
        const std::uint32_t limit = memory.load32(field + 0x30);
        std::u16string text;
        for (std::uint32_t i = 0; given != 0 && i < size; ++i) {
            const auto letter = static_cast<char16_t>(memory.load16(given + i * 2));
            if (letter == 0) break;
            text += letter;
        }
        if (text.empty()) text.assign(kName.begin(), kName.end());
        if (limit != 0 && text.size() > limit) text.resize(limit);
        if (size != 0 && text.size() >= size) text.resize(size - 1);
        for (std::uint32_t i = 0; out != 0 && size != 0 && i <= text.size(); ++i)
            memory.store16(out + i * 2, i < text.size() ? static_cast<std::uint16_t>(text[i]) : 0);
        constexpr std::uint32_t kChanged = 2;
        memory.store32(field + 0x2C, kChanged);
        memory.store32(params + 0x1C, 0);  // no error
        *status = kStarting;
        finish(ctx, 0);
    });
    rt.register_hle("sceUtility", 0xF3F76017, [status](Runtime&, Ctx& ctx) {  // sceUtilityOskGetStatus
        const std::uint32_t now = *status;
        if (now == kStarting || now == kVisible) ++*status;
        if (now == kClosing) *status = kNone;
        finish(ctx, now);
    });
    rt.register_hle("sceUtility", 0x4B85C861, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });  // sceUtilityOskUpdate
    rt.register_hle("sceUtility", 0x3DFAEBA9, [status](Runtime&, Ctx& ctx) {  // sceUtilityOskShutdownStart
        *status = kClosing;
        finish(ctx, 0);
    });
}

}  // namespace

void install_smart_bomb(Runtime& rt) {
    g_reading.clear();
    g_slow_reads.clear();
    install_modules(rt);
    install_memory_stick(rt);
    install_clock(rt);
    install_player_name(rt);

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

void call_system(Runtime& rt, std::string_view library, std::uint32_t nid, Ctx& ctx) {
    if (library != "IoFileMgrForUser") {
        rt.invoke_import(library, nid, ctx);
        return;
    }
    if (nid == kIoRead && sleep_before_read(rt, ctx)) return;
    const std::uint32_t file = ctx.gpr[4];
    const bool collects = nid == kIoPollAsync || nid == kIoWaitAsync;
    if (collects && !g_reading.contains(file)) {
        finish(ctx, kErrorNoAsync);
        return;
    }
    if (nid == kIoReadAsync) g_reading.insert(file);
    if (nid == kIoWaitAsync || nid == kIoClose) g_reading.erase(file);
    rt.invoke_import(library, nid, ctx);
    if (nid == kIoPollAsync && ctx.gpr[2] == 0) g_reading.erase(file);  // 1 means still reading
}

}  // namespace bdu2005
