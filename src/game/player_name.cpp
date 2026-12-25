#include "player_name.hpp"

#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace bomb2k5 {
namespace {

using Runtime = psprecomp::Runtime;
using Ctx = psprecomp::AllegrexContext;

enum Status : std::uint32_t { kNone, kStarting, kVisible, kDone, kClosing };

// Fields of SceUtilityOskParams and of its SceUtilityOskData.
constexpr std::uint32_t kError = 0x1C, kData = 0x34;
constexpr std::uint32_t kGiven = 0x20, kSize = 0x24, kOut = 0x28, kResult = 0x2C, kLimit = 0x30;
constexpr std::uint32_t kCancelled = 1, kChanged = 2;

struct Keyboard {
    std::uint32_t status = kNone;
    std::uint32_t data = 0;  // address of SceUtilityOskData
    NameRequest request;
    std::optional<std::optional<std::string>> answer;
};
Keyboard g_keyboard;
bool g_typing = false;

void finish(Ctx& ctx, std::uint32_t result) {
    ctx.set_gpr(2, result);
    ctx.pc = ctx.gpr[31];
}

std::string clean(const std::string& name, std::size_t limit) {
    std::string text;
    std::copy_if(name.begin(), name.end(), std::back_inserter(text), can_write);
    text.erase(0, std::min(text.find_first_not_of(' '), text.size()));
    text.resize(std::min(text.size(), limit));
    text.erase(text.find_last_not_of(' ') + 1);
    return text.empty() ? std::string(kDefaultName.substr(0, limit)) : text;
}

void write_answer(Runtime& r) {
    auto& memory = r.memory();
    const std::uint32_t out = memory.load32(g_keyboard.data + kOut);
    const auto& name = *g_keyboard.answer;
    memory.store32(g_keyboard.data + kResult, name ? kChanged : kCancelled);
    if (!name || out == 0) return;
    const std::string text = clean(*name, g_keyboard.request.limit);
    for (std::uint32_t i = 0; i <= text.size(); ++i)
        memory.store16(out + i * 2, i < text.size() ? static_cast<std::uint16_t>(text[i]) : 0);
}

}  // namespace

void let_player_type(bool on) { g_typing = on; }

std::optional<NameRequest> name_request() {
    if (g_keyboard.status != kVisible || g_keyboard.answer) return {};
    return g_keyboard.request;
}

void answer_name(const std::optional<std::string>& name) {
    if (g_keyboard.status == kVisible) g_keyboard.answer = name;
}

void install_player_name(Runtime& rt) {
    g_keyboard = {};
    // sceUtilityGetSystemParamString(id, out, size): the name of the PSP's owner
    rt.register_hle("sceUtility", 0x34B78343, [](Runtime& r, Ctx& ctx) {
        constexpr std::uint32_t kNickname = 1;
        constexpr std::uint32_t kErrorNoParam = 0x80110103;
        constexpr std::uint32_t kErrorTooLong = 0x80110102;
        const std::uint32_t out = ctx.gpr[5];
        if (ctx.gpr[4] != kNickname || out == 0) return finish(ctx, kErrorNoParam);
        if (ctx.gpr[6] <= kDefaultName.size()) return finish(ctx, kErrorTooLong);
        for (std::uint32_t i = 0; i <= kDefaultName.size(); ++i)
            r.memory().store8(out + i, i < kDefaultName.size() ? static_cast<std::uint8_t>(kDefaultName[i]) : 0);
        finish(ctx, 0);
    });
    rt.register_hle("sceUtility", 0xF6269B82, [](Runtime& r, Ctx& ctx) {  // sceUtilityOskInitStart(params)
        auto& memory = r.memory();
        const std::uint32_t params = ctx.gpr[4];
        g_keyboard = {.status = kStarting, .data = memory.load32(params + kData), .request = {}, .answer = {}};
        const std::uint32_t given = memory.load32(g_keyboard.data + kGiven);
        const std::uint32_t size = memory.load32(g_keyboard.data + kSize);  // in characters, with the final zero
        const std::uint32_t limit = memory.load32(g_keyboard.data + kLimit);
        const std::uint32_t room = size == 0 ? 0 : size - 1;
        g_keyboard.request.limit = limit == 0 ? room : std::min(limit, room);
        for (std::uint32_t i = 0; given != 0 && i < g_keyboard.request.limit; ++i) {
            const std::uint32_t letter = memory.load16(given + i * 2);
            if (letter == 0) break;
            if (letter < 0x80 && can_write(static_cast<char>(letter))) g_keyboard.request.text += static_cast<char>(letter);
        }
        // The game proposes the name of the PSP's owner, which is only ours: nobody should have to delete it.
        if (g_keyboard.request.text == kDefaultName) g_keyboard.request.text.clear();
        memory.store32(params + kError, 0);
        finish(ctx, 0);
    });
    rt.register_hle("sceUtility", 0xF3F76017, [](Runtime& r, Ctx& ctx) {  // sceUtilityOskGetStatus
        const std::uint32_t now = g_keyboard.status;
        if (now == kStarting) {
            g_keyboard.status = kVisible;
        } else if (now == kVisible) {
            if (!g_typing) g_keyboard.answer = g_keyboard.request.text;
            if (g_keyboard.answer) {
                write_answer(r);
                g_keyboard.status = kDone;
            }
        } else if (now == kClosing) {
            g_keyboard.status = kNone;
        }
        finish(ctx, now);
    });
    rt.register_hle("sceUtility", 0x4B85C861, [](Runtime&, Ctx& ctx) { finish(ctx, 0); });  // sceUtilityOskUpdate
    rt.register_hle("sceUtility", 0x3DFAEBA9, [](Runtime&, Ctx& ctx) {  // sceUtilityOskShutdownStart
        g_keyboard.status = kClosing;
        finish(ctx, 0);
    });
}

}  // namespace bomb2k5
