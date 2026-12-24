// SPDX-License-Identifier: MIT
#include "region_jit.hpp"

#include "arm64_compiler.hpp"
#include "region_translator.hpp"

#include "psprecomp/interpreter.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <deque>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#elif defined(__aarch64__) && !defined(_WIN32)
#include <sys/mman.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#endif
#endif

namespace regionjit {
namespace {

using Function = std::uint32_t (*)(std::uint32_t block);

constexpr std::uint32_t kDispatches = 512;  // regions run before the host looks at the clock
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
    std::deque<psprecomp::DecodedInstruction> kept;  // for the helper, which gets the position
    std::map<int, std::vector<std::vector<std::uint32_t>>> compiling;  // module -> blocks of its regions
    int next_module = 1;
    bool counting = false;
    Stats stats;
    std::exception_ptr failure;  // of a helper, thrown again when the generated code has returned
};
Engine g;

std::uint32_t index_of(std::uint32_t pc) { return (pc - g.config.code_start) >> 2; }
bool is_code(std::uint32_t pc) { return pc >= g.config.code_start && pc < g.config.code_end && (pc & 3) == 0; }

std::uint32_t run_instruction(std::uint32_t instruction, std::uint32_t pc) {
    const auto& d = g.kept[instruction];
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

#ifdef __EMSCRIPTEN__

constexpr std::size_t kModuleRegions = 64;  // more would delay the first of them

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

#else

// ---- ARM64 ----

constexpr std::size_t kCodeMemory = 64u << 20;  // of which Config::code_memory is used
constexpr std::size_t kRegionsPerFrame = 24;  // each takes a fraction of a millisecond, and the game waits
// A frame that loads a level can run millions of blocks. So one region is also translated every time the interpreter
// has worked about as long as that takes.
constexpr std::uint32_t kBlocksPerRegion = 2048;

/// Memory for the generated code. Where the system does not allow writing and running at the same time, it switches.
class CodeMemory {
public:
    CodeMemory() {
#if defined(__aarch64__) && !defined(_WIN32)
        int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#ifdef __APPLE__
        flags |= MAP_JIT;
#endif
        void* p = mmap(nullptr, kCodeMemory, PROT_READ | PROT_WRITE | PROT_EXEC, flags, -1, 0);
#ifndef __APPLE__
        if (p == MAP_FAILED) {
            p = mmap(nullptr, kCodeMemory, PROT_READ | PROT_WRITE, flags, -1, 0);
            if (p != MAP_FAILED && mprotect(p, kCodeMemory, PROT_READ | PROT_EXEC) != 0) {
                munmap(p, kCodeMemory);
                p = MAP_FAILED;
            }
            switches_ = true;
        }
#endif
        if (p != MAP_FAILED) data_ = static_cast<std::uint8_t*>(p);
#endif
    }
    ~CodeMemory() {
#if defined(__aarch64__) && !defined(_WIN32)
        if (data_ != nullptr) munmap(data_, kCodeMemory);
#endif
    }
    CodeMemory(const CodeMemory&) = delete;
    CodeMemory& operator=(const CodeMemory&) = delete;

    [[nodiscard]] std::uint8_t* data() const { return data_; }
    bool write([[maybe_unused]] std::size_t at, [[maybe_unused]] const std::vector<std::uint32_t>& words) {
#if defined(__aarch64__) && !defined(_WIN32)
        const std::size_t size = words.size() * 4;
#ifdef __APPLE__
        pthread_jit_write_protect_np(0);
        std::memcpy(data_ + at, words.data(), size);
        pthread_jit_write_protect_np(1);
        sys_icache_invalidate(data_ + at, size);
#else
        const auto page = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
        const std::size_t from = at / page * page;
        const std::size_t length = at + size - from;
        if (switches_ && mprotect(data_ + from, length, PROT_READ | PROT_WRITE) != 0) return false;
        std::memcpy(data_ + at, words.data(), size);
        if (switches_ && mprotect(data_ + from, length, PROT_READ | PROT_EXEC) != 0) return false;
        __builtin___clear_cache(reinterpret_cast<char*>(data_ + at), reinterpret_cast<char*>(data_ + at + size));
#endif
        return true;
#else
        return false;
#endif
    }

private:
    std::uint8_t* data_ = nullptr;
    [[maybe_unused]] bool switches_ = false;
};

Arm64Machine* g_machine = nullptr;

struct Arm64 {
    std::unique_ptr<CodeMemory> own;
    std::vector<std::uint32_t> emulated;  // instead of `own`, with a machine
    std::uint8_t* code = nullptr;
    std::size_t used = 0;  // words
    arm64::Stubs stubs;
    arm64::Links links;
    std::vector<arm64::Entry> entries;
    int running = 0;  // calls of generated code that have not returned yet: a system call may run the game again
    bool full = false;
};
Arm64 a;

/// A C++ exception cannot cross the generated code: it waits here.
template <typename F> std::uint32_t guarded(F&& f) {
    try {
        return f();
    } catch (...) {
        if (!g.failure) g.failure = std::current_exception();
        return 0;
    }
}
std::uint32_t guarded_instruction(std::uint32_t instruction, std::uint32_t pc, std::uint32_t) {
    return guarded([&] { return run_instruction(instruction, pc); });
}
std::uint32_t guarded_memory(std::uint32_t kind, std::uint32_t address, std::uint32_t value) {
    return guarded([&] { return slow_memory(kind, address, value); });
}

bool write_code(std::size_t at, const std::vector<std::uint32_t>& words) {
    if (g_machine == nullptr) return a.own->write(at * 4, words);
    std::copy(words.begin(), words.end(), a.emulated.begin() + static_cast<std::ptrdiff_t>(at));
    g_machine->changed(a.code + at * 4, words.size() * 4);
    return true;
}

void start_arm64() {
    auto& memory = g.runtime->memory();
    a.entries.assign(g.entries.size(), {});
    if (g_machine != nullptr) {
        a.emulated.assign(kCodeMemory / 4, 0);
        a.code = reinterpret_cast<std::uint8_t*>(a.emulated.data());
    } else {
        if (!a.own) a.own = std::make_unique<CodeMemory>();
        a.code = a.own->data();
    }
    if (a.code == nullptr) return;
    a.links = {&g.runtime->cpu(), memory.raw_pointer(0x08000000, memory.size()), a.entries.data(), 0};
    std::array<std::uint64_t, 2> functions{};
    if (g_machine == nullptr)
        functions = {reinterpret_cast<std::uintptr_t>(&guarded_instruction), reinterpret_cast<std::uintptr_t>(&guarded_memory)};
    a.stubs = arm64::make_stubs(g.config.code_start, static_cast<std::uint32_t>(g.entries.size()), memory.size(), functions);
    a.used = a.stubs.code.size();
    if (g_machine != nullptr) {
        const std::uint8_t* const places[2] = {a.code + a.stubs.place[0] * 4, a.code + a.stubs.place[1] * 4};
        const Arm64Machine::Helper helpers[2] = {&guarded_instruction, &guarded_memory};
        g_machine->prepare(a.code, kCodeMemory, places, helpers);
        g_machine->share(a.links.context, sizeof(psprecomp::AllegrexContext));
        g_machine->share(a.links.ram, memory.size());
        g_machine->share(a.entries.data(), a.entries.size() * sizeof(arm64::Entry));
        g_machine->share(&a.links, sizeof a.links);
    }
    if (!write_code(0, a.stubs.code)) a.code = nullptr;
}

void add_region(const Region& region) {
    const auto made = arm64::compile(region.function.data, region.blocks.size(), g.runtime->memory().size(), a.stubs, static_cast<std::uint32_t>(a.used));
    if ((a.used + made.code.size()) * 4 > std::min(kCodeMemory, g.config.code_memory)) {
        a.full = true;
        return;
    }
    if (made.code.empty() || !write_code(a.used, made.code)) {
        ++g.stats.failed;
        return;
    }
    for (std::size_t b = 0; b < region.blocks.size(); ++b) {
        auto& entry = a.entries[index_of(region.blocks[b])];
        if (entry.code == nullptr) entry.code = a.code + (a.used + made.entries[b]) * 4;
    }
    a.used += made.code.size();
    ++g.stats.modules;
    g.stats.bytes += made.code.size() * 4;
}

/// Starts again with empty code memory. What the game uses now is soon back, what it used in other places is not.
void throw_code_away() {
    a.entries.assign(a.entries.size(), {});
    for (Entry& e : g.entries) e.runs = 0;
    g.wanted.clear();
    g.kept.clear();
    a.used = a.stubs.code.size();
    a.full = false;
    ++g.stats.restarts;
}

/// Runs translated code from `code` on. Returns as a region does; `left` is how many more may run.
std::uint32_t enter(const void* code, std::uint32_t& left) {
    a.links.dispatches = left;
    const std::uint8_t* const function = a.code + a.stubs.enter * 4;
    std::uint32_t next = 0;
    ++a.running;
    if (g_machine != nullptr) {
        next = g_machine->call(function, code, &a.links);
    } else {
        using Enter = std::uint32_t (*)(const void*, arm64::Links*);
        next = reinterpret_cast<Enter>(reinterpret_cast<std::uintptr_t>(function))(code, &a.links);
    }
    --a.running;
    g.stats.calls += left - a.links.dispatches;
    left = a.links.dispatches;
    if (g.failure) std::rethrow_exception(std::exchange(g.failure, nullptr));
    return next;
}

#endif

}  // namespace

bool available() {
#ifdef __EMSCRIPTEN__
    return regionjit_can_compile() != 0;
#elif defined(__aarch64__) && !defined(_WIN32)
    if (g_machine != nullptr) return true;
    static const bool allowed = CodeMemory().data() != nullptr;
    return allowed;
#else
    return g_machine != nullptr;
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
#ifndef __EMSCRIPTEN__
    start_arm64();
#endif
}

namespace {

/// Translates the regions that wait, at most `limit` of them on ARM64.
void compile_wanted([[maybe_unused]] std::size_t limit) {
    Environment e;
    e.read_code = [](std::uint32_t pc) { return g.runtime->memory().aot_load32(pc); };
    e.is_code = is_code;
    e.is_registered = [](std::uint32_t pc) { return is_code(pc) && g.registered[index_of(pc)]; };
    e.keep = [](const psprecomp::DecodedInstruction& d) {
        g.kept.push_back(d);
        return static_cast<std::uint32_t>(g.kept.size() - 1);
    };
    auto& memory = g.runtime->memory();
    e.ram_size = memory.size();
#ifdef __EMSCRIPTEN__
    e.context = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&g.runtime->cpu()));
    e.ram = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(memory.raw_pointer(0x08000000, e.ram_size)));

    for (std::size_t from = 0; from < g.wanted.size(); from += kModuleRegions) {
        std::vector<Region> regions;
        std::vector<std::vector<std::uint32_t>> blocks;
        for (std::size_t i = from; i < std::min(from + kModuleRegions, g.wanted.size()); ++i) {
            if (g.entries[index_of(g.wanted[i])].function != nullptr) continue;  // meanwhile part of another region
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
    g.wanted.clear();
#else
    e.context = arm64::kContextWindow;
    e.ram = arm64::kRamWindow;
    if (a.code == nullptr) {
        g.wanted.clear();
        return;
    }
    if (a.full) {
        if (a.running > 0) return;
        throw_code_away();
        return;
    }
    std::size_t done = 0;
    for (std::size_t made = 0; done < g.wanted.size() && made < limit && !a.full; ++done) {
        const std::uint32_t pc = g.wanted[done];
        if (a.entries[index_of(pc)].code != nullptr) continue;  // meanwhile part of another region
        const Region region = translate(e, pc);
        if (region.function.data.empty()) continue;
        ++made;
        ++g.stats.regions;
        g.stats.blocks += region.blocks.size();
        add_region(region);
    }
    g.wanted.erase(g.wanted.begin(), g.wanted.begin() + static_cast<std::ptrdiff_t>(done));
#endif
}

}  // namespace

void compile_pending() {
#ifdef __EMSCRIPTEN__
    compile_wanted(g.wanted.size());
#else
    compile_wanted(g.config.background ? kRegionsPerFrame : g.wanted.size());
#endif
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
#ifndef __EMSCRIPTEN__
            if (a.entries[at].code != nullptr && !interpret) {
                std::uint32_t left = kDispatches - i;
                const std::uint32_t next = enter(a.entries[at].code, left);
                ctx.pc = next & ~3u;
                if ((next & kFailed) != 0) return;
                interpret = (next & kPrefixPending) != 0;
                i = kDispatches - left - 1;  // the loop adds the last one
                continue;
            }
#endif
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
#ifndef __EMSCRIPTEN__
        if (!g.wanted.empty() && g.stats.interpreted % kBlocksPerRegion == 0) compile_wanted(1);
#endif
        if (!psprecomp::interpret_one_block(runtime, ctx)) return;
        interpret = prefixes_wait();
    }
}

Stats stats() { return g.stats; }
void count_helpers(bool on) { g.counting = on; }

#ifndef __EMSCRIPTEN__
void set_arm64_machine(Arm64Machine* machine) { g_machine = machine; }
#else
void set_arm64_machine(Arm64Machine*) {}
#endif

}  // namespace regionjit

#ifdef __EMSCRIPTEN__
extern "C" EMSCRIPTEN_KEEPALIVE void regionjit_ready(int module, std::uint32_t first) { regionjit::ready(module, first); }
#endif
