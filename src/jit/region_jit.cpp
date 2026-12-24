// SPDX-License-Identifier: MIT
#include "region_jit.hpp"

#include "region_translator.hpp"

#include "psprecomp/interpreter.hpp"

#include <algorithm>
#include <deque>
#include <stdexcept>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

namespace regionjit {
namespace {

using Function = std::uint32_t (*)(std::uint32_t block);

constexpr std::uint32_t kDispatches = 4096;  // regions run before the host looks at the clock
constexpr std::size_t kModuleRegions = 64;   // more would delay the first of them
constexpr std::uint16_t kNever = 0xFFFF;

struct Entry {
    Function function = nullptr;
    std::uint16_t block = 0;
    std::uint16_t runs = 0;  // in the interpreter; kNever: do not translate
};

struct Engine {
    psprecomp::Runtime* runtime = nullptr;
    Config config;
    std::vector<Entry> entries;        // one for each word of code
    std::vector<bool> registered;      // the same: functions of the host
    std::vector<std::uint32_t> wanted;
    std::deque<psprecomp::DecodedInstruction> kept;  // for the helper: their addresses must not change
    std::map<int, std::vector<std::vector<std::uint32_t>>> compiling;  // module -> blocks of its regions
    int next_module = 1;
    bool counting = false;
    Stats stats;
};
Engine g;

std::uint32_t index_of(std::uint32_t pc) { return (pc - g.config.code_start) >> 2; }
bool is_code(std::uint32_t pc) { return pc >= g.config.code_start && pc < g.config.code_end && (pc & 3) == 0; }

#ifdef __EMSCRIPTEN__

std::uint32_t run_instruction(std::uint32_t instruction, std::uint32_t pc) {
    const auto& d = *reinterpret_cast<const psprecomp::DecodedInstruction*>(static_cast<std::uintptr_t>(instruction));
    if (g.counting) ++g.stats.helpers[static_cast<int>(d.kind)];
    return psprecomp::interpret_instruction(*g.runtime, g.runtime->cpu(), d, pc) ? 1 : 0;
}

std::uint32_t slow_memory(std::uint32_t kind, std::uint32_t address, std::uint32_t value) {
    auto& m = g.runtime->memory();
    switch (static_cast<Slow>(kind)) {
        case Slow::Load8: return m.aot_load8(address);
        case Slow::Load16: return m.aot_load16(address);
        case Slow::Load32: return m.aot_load32(address);
        case Slow::LoadLeft: return m.aot_load_word_left(address, value);
        case Slow::LoadRight: return m.aot_load_word_right(address, value);
        case Slow::Store8: m.aot_store8(address, static_cast<std::uint8_t>(value)); return 0;
        case Slow::Store16: m.aot_store16(address, static_cast<std::uint16_t>(value)); return 0;
        case Slow::Store32: m.aot_store32(address, value); return 0;
        case Slow::StoreLeft: m.aot_store_word_left(address, value); return 0;
        case Slow::StoreRight: m.aot_store_word_right(address, value); return 0;
        case Slow::FloatToWord: return g.runtime->cpu().fpu_float_to_word(std::bit_cast<float>(address), 4);
    }
    return 0;
}

EM_JS(int, regionjit_pages, (), { return wasmMemory.buffer.byteLength / 65536; });
EM_JS(int, regionjit_shared, (), { return typeof SharedArrayBuffer !== "undefined" && wasmMemory.buffer instanceof SharedArrayBuffer ? 1 : 0; });
EM_JS(int, regionjit_can_compile, (), {
    try {
        return new WebAssembly.Module(new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0])) ? 1 : 0;
    } catch (e) {
        return 0;
    }
});

// The new functions go in the program's own table, so that C++ calls them like any other function pointer.
EM_JS(void, regionjit_compile, (const std::uint8_t* data, int size, int functions, int module, int background, void* run_instruction, void* slow_memory), {
    const bytes = HEAPU8.slice(data, data + size);
    const imports = { e: { m: wasmMemory, o: wasmTable.get(run_instruction), s: wasmTable.get(slow_memory) } };
    const ready = (instance) => {
        const first = wasmTable.grow(functions);
        for (let i = 0; i < functions; i++) wasmTable.set(first + i, instance.exports[i]);
        _regionjit_ready(module, first);
    };
    const failed = (error) => {
        console.warn("[regionjit] " + error);
        _regionjit_ready(module, 0);
    };
    if (background) {
        WebAssembly.instantiate(bytes, imports).then((made) => ready(made.instance), failed);
        return;
    }
    let instance;
    try {
        instance = new WebAssembly.Instance(new WebAssembly.Module(bytes), imports);
    } catch (error) {
        failed(error);
        return;
    }
    ready(instance);
});

void ready(int module, std::uint32_t first) {
    const auto it = g.compiling.find(module);
    if (it == g.compiling.end()) return;  // of a session that has ended
    if (first == 0) ++g.stats.failed;
    for (std::size_t r = 0; first != 0 && r < it->second.size(); ++r) {
        const auto function = reinterpret_cast<Function>(static_cast<std::uintptr_t>(first + r));
        const auto& blocks = it->second[r];
        for (std::size_t b = 0; b < blocks.size(); ++b) {
            Entry& e = g.entries[index_of(blocks[b])];
            if (e.function == nullptr) e = {function, static_cast<std::uint16_t>(b), 0};
        }
    }
    g.compiling.erase(it);
}

#endif

}  // namespace

bool available() {
#ifdef __EMSCRIPTEN__
    return regionjit_can_compile() != 0;
#else
    return false;
#endif
}

void start(psprecomp::Runtime& runtime, const Config& config) {
    const int next_module = g.next_module;
    g = Engine{};
    g.next_module = next_module;
    g.runtime = &runtime;
    g.config = config;
    const std::size_t words = (config.code_end - config.code_start) / 4;
    g.entries.resize(words);
    g.registered.resize(words);
    for (std::size_t i = 0; i < words; ++i) g.registered[i] = runtime.has_function(config.code_start + static_cast<std::uint32_t>(i) * 4);
}

void compile_pending() {
#ifdef __EMSCRIPTEN__
    Environment e;
    e.read_code = [](std::uint32_t pc) { return g.runtime->memory().aot_load32(pc); };
    e.is_code = is_code;
    e.is_registered = [](std::uint32_t pc) { return is_code(pc) && g.registered[index_of(pc)]; };
    e.keep = [](const psprecomp::DecodedInstruction& d) {
        g.kept.push_back(d);
        return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&g.kept.back()));
    };
    auto& memory = g.runtime->memory();
    e.context = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&g.runtime->cpu()));
    e.ram_size = memory.size();
    e.ram = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(memory.raw_pointer(0x08000000, e.ram_size)));

    for (std::size_t from = 0; from < g.wanted.size(); from += kModuleRegions) {
        std::vector<Region> regions;
        std::vector<std::vector<std::uint32_t>> blocks;
        for (std::size_t i = from; i < std::min(from + kModuleRegions, g.wanted.size()); ++i) {
            Region region = translate(e, g.wanted[i]);
            if (region.function.data.empty()) continue;
            ++g.stats.regions;
            g.stats.blocks += region.blocks.size();
            blocks.push_back(region.blocks);
            regions.push_back(std::move(region));
        }
        if (regions.empty()) continue;
        const auto module = make_module(regions, static_cast<std::uint32_t>(regionjit_pages()), regionjit_shared() != 0);
        ++g.stats.modules;
        g.stats.bytes += module.size();
        const int id = g.next_module++;
        g.compiling[id] = std::move(blocks);
        regionjit_compile(module.data(), static_cast<int>(module.size()), static_cast<int>(regions.size()), id, g.config.background ? 1 : 0,
                          reinterpret_cast<void*>(&run_instruction), reinterpret_cast<void*>(&slow_memory));
    }
#endif
    g.wanted.clear();
}

void run(psprecomp::Runtime& runtime, psprecomp::AllegrexContext& ctx) {
    if (&runtime != g.runtime || &ctx != &runtime.cpu()) {
        psprecomp::interpret(runtime, ctx);
        return;
    }
    const auto prefixes_wait = [&ctx] { return ctx.vfpu_ctrl[0] != 0xE4 || ctx.vfpu_ctrl[1] != 0xE4 || ctx.vfpu_ctrl[2] != 0; };
    bool interpret = prefixes_wait();
    for (std::uint32_t i = 0; i < kDispatches; ++i) {
        const std::uint32_t pc = ctx.pc;
        if (is_code(pc)) {
            const std::uint32_t at = index_of(pc);
            if (i != 0 && g.registered[at]) return;
            Entry& e = g.entries[at];
            if (e.function != nullptr && !interpret) {
                ++g.stats.calls;
                const std::uint32_t next = e.function(e.block);
                ctx.pc = next & ~3u;
                if ((next & kFailed) != 0) return;
                interpret = (next & kPrefixPending) != 0;
                continue;
            }
            if (e.function == nullptr && e.runs != kNever && ++e.runs >= g.config.threshold) {
                e.runs = kNever;
                g.wanted.push_back(pc);
                if (!g.config.background) compile_pending();
            }
        } else if (i != 0 && runtime.has_function(pc)) {
            return;  // the end of a thread, for example
        }
        ++g.stats.interpreted;
        if (!psprecomp::interpret_one_block(runtime, ctx)) return;
        interpret = prefixes_wait();
    }
}

Stats stats() { return g.stats; }
void count_helpers(bool on) { g.counting = on; }

}  // namespace regionjit

#ifdef __EMSCRIPTEN__
extern "C" EMSCRIPTEN_KEEPALIVE void regionjit_ready(int module, std::uint32_t first) { regionjit::ready(module, first); }
#endif
