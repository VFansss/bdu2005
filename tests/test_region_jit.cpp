// The translator against the interpreter: random programs must leave the same registers and memory.
// In Node it tests WebAssembly, on an ARM64 processor its own code. On others it needs BOMB2K5_UNICORN, see
// unicorn_machine.hpp, and otherwise it is skipped. An argument changes the random seed.
#include "region_jit.hpp"

#ifndef __EMSCRIPTEN__
#include "unicorn_machine.hpp"
#endif

#include "psprecomp/decoder.hpp"
#include "psprecomp/interpreter.hpp"
#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace {

using K = psprecomp::OpcodeKind;
using Ctx = psprecomp::AllegrexContext;

constexpr std::uint32_t kCode = 0x08900000;
constexpr std::uint32_t kCodeSize = 0x100000;
constexpr std::size_t kCodeMemory = 1u << 17;    // little, so that it is full now and then
constexpr std::uint32_t kEnd = 0x08800000;       // where every program returns
constexpr std::uint32_t kWindow = 0x08B00000;    // memory that the programs use
constexpr std::uint32_t kWindowSize = 0x20000;
constexpr std::uint32_t kTwins = 0x08D00000;     // see forget_blocks
constexpr std::uint32_t kVram = 0x04000000;
constexpr std::uint32_t kReturnRegister = 27;
constexpr std::uint32_t kJrEnd = (kReturnRegister << 21) | 8;

const std::string kNotEnded = "did not end";

std::mt19937 g_random;
std::uint32_t below(std::uint32_t n) { return std::uniform_int_distribution<std::uint32_t>(0, n - 1)(g_random); }

std::uint32_t random_float() {
    static constexpr float kNice[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 2.0f, 1e30f, -1e30f, 1e-30f, 3.5f, 2.5f, -2.5f, 2147483648.0f};
    switch (below(12)) {
        case 0: return 0x7F800000u | (below(2) << 31);  // infinity
        case 1: return 0x7FC00000u;                     // not a number
        case 2: case 3: case 4: return std::bit_cast<std::uint32_t>(kNice[below(std::size(kNice))]);
        default: return std::bit_cast<std::uint32_t>((static_cast<float>(below(2'000'000)) - 1'000'000.0f) / 1000.0f);
    }
}

/// Instructions of each kind, found by decoding random words.
std::map<K, std::vector<std::uint32_t>> find_instructions() {
    static constexpr std::uint32_t kMajor[] = {0, 0, 1, 0x11, 0x11, 0x12, 0x18, 0x19, 0x1B, 0x1C, 0x1F, 0x32, 0x34, 0x34, 0x34, 0x35, 0x36, 0x37, 0x3A, 0x3C, 0x3D, 0x3E};
    std::map<K, std::vector<std::uint32_t>> found;
    for (int i = 0; i < 1'500'000; ++i) {
        std::uint32_t w = g_random();
        if (below(3) != 0) w = (w & 0x03FFFFFFu) | (kMajor[below(std::size(kMajor))] << 26);
        if (below(2) != 0) w &= ~0x7C0u;                                       // fields that are often zero
        if ((w >> 26) == 0x11 && below(2) != 0) w = (w & ~0x03E00000u) | (16u << 21);  // .s arithmetic
        const auto d = psprecomp::decode_allegrex(w);
        if (d.kind == K::Unsupported || d.kind == K::Syscall) continue;
        auto& list = found[d.kind];
        if (list.size() < 400) list.push_back(w);
    }
    return found;
}

struct State {
    Ctx cpu;
    std::vector<std::uint8_t> ram;
    std::vector<std::uint8_t> vram;
};

class Tester {
public:
    Tester() {
        rt_.register_function(kEnd, [](psprecomp::Runtime&, Ctx&) {}, "end");
        instructions_ = find_instructions();
        for (const auto& [kind, words] : instructions_) {
            const auto d = psprecomp::decode_allegrex(words.front());
            (d.has_delay_slot() ? branches_ : bodies_).push_back(kind);
        }
        std::cout << bodies_.size() << " kinds of instruction, " << branches_.size() << " of branch\n";
    }

    bool run(int single, int programs) {
        restart();
        for (const K kind : bodies_)
            for (int i = 0; i < single; ++i) check({pick(kind)}, false);
        for (int i = 0; i < programs; ++i) check({}, true);
        count();
        std::cout << checked_ << " programs compared, " << skipped_ << " skipped, " << failures_ << " different; " << refused_ << " refused, " << calls_ << " calls of translated code, " << restarts_ << " times out of memory\n";
        return failures_ == 0 && refused_ == 0 && calls_ > static_cast<std::uint64_t>(checked_) && checked_ > (single * static_cast<int>(bodies_.size()) + programs) / 2;
    }

private:
    std::uint32_t pick(K kind) const {
        const auto& words = instructions_.at(kind);
        return words[below(static_cast<std::uint32_t>(words.size()))];
    }

    std::uint8_t* memory(std::uint32_t address, std::uint32_t size) { return rt_.memory().raw_pointer(address, size); }

    void count() {  // before the numbers are cleared
        refused_ += regionjit::stats().failed;
        calls_ += regionjit::stats().calls;
        restarts_ += regionjit::stats().restarts;
    }

    void restart() {
        count();
        next_ = kCode;
        regionjit::start(rt_, {.code_start = kCode, .code_end = kCode + kCodeSize, .threshold = 1, .code_memory = kCodeMemory, .background = false});
    }

    std::vector<std::uint32_t> straight(std::vector<std::uint32_t> words) {
        std::vector<std::uint32_t> program;
        for (std::uint32_t which = 0; which < 3; ++which)
            if (below(8) == 0) program.push_back(0xDC000000u | (which << 24) | (g_random() & (which == 2 ? 0xFFFu : 0xFFFFFu)));
        program.insert(program.end(), words.begin(), words.end());
        program.push_back(kJrEnd);
        program.push_back(0);
        return program;
    }

    /// Blocks joined by random branches, loops included. Most end; the caller gives up on the others.
    std::vector<std::uint32_t> branching() {
        const std::uint32_t blocks = 2 + below(8);
        std::vector<std::uint32_t> starts;
        std::vector<std::pair<std::size_t, std::uint32_t>> targets;  // position of the branch, block
        std::vector<std::uint32_t> program;
        for (std::uint32_t b = 0; b < blocks; ++b) {
            starts.push_back(static_cast<std::uint32_t>(program.size()));
            for (std::uint32_t i = below(8); i > 0; --i) program.push_back(pick(bodies_[below(static_cast<std::uint32_t>(bodies_.size()))]));
            K kind = branches_[below(static_cast<std::uint32_t>(branches_.size()))];
            if (kind == K::Jr || kind == K::Jalr) kind = K::J;
            targets.emplace_back(program.size(), below(blocks + 1));
            program.push_back(pick(kind));
            if (program.back() >> 28 == 5 && below(4) == 0) program.push_back(0x0000000D);  // beql, bnel, blezl, bgtzl: break
            else program.push_back(below(3) == 0 ? 0 : pick(bodies_[below(static_cast<std::uint32_t>(bodies_.size()))]));
        }
        starts.push_back(static_cast<std::uint32_t>(program.size()));
        program.push_back(kJrEnd);
        program.push_back(0);
        for (const auto& [at, block] : targets) {
            const auto d = psprecomp::decode_allegrex(program[at]);
            if (d.kind == K::J || d.kind == K::Jal) program[at] = (program[at] & 0xFC000000u) | (((next_ >> 2) + starts[block]) & 0x03FFFFFFu);
            else program[at] = (program[at] & 0xFFFF0000u) | ((starts[block] - static_cast<std::uint32_t>(at) - 1) & 0xFFFFu);
        }
        return program;
    }

    void random_state() {
        Ctx& c = rt_.cpu();
        for (std::uint32_t r = 1; r < 32; ++r) {
            const std::uint32_t inside = kWindow + 0x8000 + below(0x10000);
            switch (below(8)) {
                case 0: c.gpr[r] = kVram + 0x8000 + (below(0x4000) & ~3u); break;
                case 1: c.gpr[r] = (inside & ~15u) | 0x40000000u; break;  // uncached
                case 2: c.gpr[r] = inside; break;                         // not aligned
                case 3: c.gpr[r] = below(3) - 1; break;
                case 4: c.gpr[r] = g_random(); break;
                default: c.gpr[r] = inside & ~15u; break;
            }
        }
        c.hi = g_random();
        c.lo = g_random();
        c.fcr31 = (below(2) << 23) | (below(4) == 0 ? below(4) : 0);
        for (float& f : c.fpr) f = std::bit_cast<float>(random_float());
        for (float& f : c.vfpu) f = std::bit_cast<float>(random_float());
        c.vfpu_ctrl[0] = c.vfpu_ctrl[1] = 0xE4;
        c.vfpu_ctrl[2] = 0;
        c.vfpu_ctrl[3] = below(64);
        c.pc = next_;
        std::uint8_t* ram = memory(kWindow, kWindowSize);
        for (int i = 0; i < 256; ++i) {
            const std::uint32_t value = below(2) == 0 ? random_float() : g_random();
            std::memcpy(ram + (below(kWindowSize / 4) * 4), &value, 4);
        }
    }

    State save() {
        const std::uint8_t* ram = memory(kWindow, kWindowSize);
        const std::uint8_t* vram = memory(kVram, 0x18000);
        return {rt_.cpu(), {ram, ram + kWindowSize}, {vram, vram + 0x18000}};
    }
    void restore(const State& s) {
        rt_.cpu() = s.cpu;
        std::copy(s.ram.begin(), s.ram.end(), memory(kWindow, kWindowSize));
        std::copy(s.vram.begin(), s.vram.end(), memory(kVram, 0x18000));
    }

    void check(std::vector<std::uint32_t> words, bool with_branches) {
        const auto program = with_branches ? branching() : straight(std::move(words));
        if (next_ + program.size() * 4 + 64 > kCode + kCodeSize) restart();
        const auto placed = with_branches ? branching_at(program) : program;
        std::memcpy(memory(next_, static_cast<std::uint32_t>(placed.size()) * 4), placed.data(), placed.size() * 4);
        random_state();
        rt_.cpu().gpr[kReturnRegister] = kEnd;
        const State before = save();
        const std::string problem = compare_runs(before, static_cast<std::uint32_t>(placed.size()) * 4);
        if (problem != kNotEnded) {
            ++checked_;
            if (!problem.empty() && ++failures_ <= 12) explain(placed, before, problem);
        } else {
            ++skipped_;
        }
        restore(before);
        next_ += static_cast<std::uint32_t>(placed.size()) * 4 + 16;
    }

    /// The interpreter remembers decoded blocks and checks only their first and last word. Real code does not change,
    /// programs of this test do: replace what it remembers with blocks whose addresses fall in the same places.
    void forget_blocks(std::uint32_t size) {
        for (std::uint32_t at = next_; at < next_ + size; at += 4) {
            const std::uint32_t twin = kTwins + (at & 0xFFFFu);
            const std::uint32_t words[2] = {kJrEnd, 0};
            std::memcpy(memory(twin, 8), words, 8);
            rt_.cpu().gpr[kReturnRegister] = kEnd;
            rt_.cpu().pc = twin;
            (void)psprecomp::interpret_one_block(rt_, rt_.cpu());
        }
    }

    /// Runs the program at next_ with both, from the same state. Empty when they agree.
    std::string compare_runs(const State& before, std::uint32_t size) {
        forget_blocks(size);
        restore(before);
        bool ended = false;
        try {
            for (int i = 0; i < 300 && !ended; ++i) {
                const bool goes_on = psprecomp::interpret_one_block(rt_, rt_.cpu());
                ended = rt_.cpu().pc == kEnd;
                if (!goes_on && !ended) break;
            }
        } catch (const std::exception&) {}  // an address outside memory
        if (!ended) return kNotEnded;
        const State expected = save();
        // Twice: the first run translates, the second is all translated.
        for (int round = 0; round < 2; ++round) {
            restore(before);
            std::string problem;
            try {
                for (int i = 0; i < 50 && rt_.cpu().pc != kEnd; ++i) regionjit::run(rt_, rt_.cpu());
                problem = difference(expected, save());
            } catch (const std::exception& e) {
                problem = e.what();
            }
            if (!problem.empty()) return problem;
        }
        return {};
    }

    /// Removes from a failing program every instruction that it does not need to fail, then prints it.
    void explain(std::vector<std::uint32_t> program, const State& before, std::string problem) {
        const std::uint32_t size = static_cast<std::uint32_t>(program.size()) * 4;
        for (std::size_t i = 0; i + 2 < program.size(); ++i) {
            const std::uint32_t old = std::exchange(program[i], 0u);
            if (old == 0) continue;
            std::memcpy(memory(next_, size), program.data(), size);
            count();
            regionjit::start(rt_, {.code_start = kCode, .code_end = kCode + kCodeSize, .threshold = 1, .background = false});
            const std::string now = compare_runs(before, size);
            if (now.empty() || now == kNotEnded) program[i] = old;
            else problem = now;
        }
        std::cout << "DIFFERENT: " << problem << '\n';
        for (std::size_t i = 0; i < program.size(); ++i)
            if (program[i] != 0)
                std::cout << "    " << std::setw(3) << i << ' ' << std::hex << std::setw(8) << std::setfill('0') << program[i] << std::dec << std::setfill(' ') << ' ' << psprecomp::decode_allegrex(program[i]).mnemonic << '\n';
    }

    /// `branching` uses next_ for its jumps: when check() starts again from the beginning they must move too.
    std::vector<std::uint32_t> branching_at(const std::vector<std::uint32_t>& program) const {
        auto moved = program;
        for (std::uint32_t& w : moved) {
            const auto d = psprecomp::decode_allegrex(w);
            if (d.kind != K::J && d.kind != K::Jal) continue;
            const std::uint32_t target = (d.target << 2) | 0x08000000u;
            if (target < next_ || target >= next_ + program.size() * 4) w = (w & 0xFC000000u) | (((next_ >> 2) + static_cast<std::uint32_t>(program.size()) - 2) & 0x03FFFFFFu);
        }
        return moved;
    }

    static bool same(std::uint32_t a, std::uint32_t b) {
        return a == b || (std::isnan(std::bit_cast<float>(a)) && std::isnan(std::bit_cast<float>(b)));  // the payload may differ
    }
    static std::string difference(const State& a, const State& b) {
        std::string text;
        const auto compare = [&](const char* name, std::size_t i, std::uint32_t x, std::uint32_t y, bool number) {
            if (number ? same(x, y) : x == y) return;
            char line[96];
            std::snprintf(line, sizeof line, "%s%u: %08x, translated %08x; ", name, static_cast<unsigned>(i), x, y);
            text += line;
        };
        const auto bits = [](float f) { return std::bit_cast<std::uint32_t>(f); };
        for (std::size_t i = 0; i < 32; ++i) compare("r", i, a.cpu.gpr[i], b.cpu.gpr[i], true);
        for (std::size_t i = 0; i < 32; ++i) compare("f", i, bits(a.cpu.fpr[i]), bits(b.cpu.fpr[i]), true);
        for (std::size_t i = 0; i < 128; ++i) compare("lane", i, bits(a.cpu.vfpu[i]), bits(b.cpu.vfpu[i]), true);
        for (std::size_t i = 0; i < 16; ++i) compare("control", i, a.cpu.vfpu_ctrl[i], b.cpu.vfpu_ctrl[i], false);
        compare("hi", 0, a.cpu.hi, b.cpu.hi, false);
        compare("lo", 0, a.cpu.lo, b.cpu.lo, false);
        compare("fcr", 31, a.cpu.fcr31, b.cpu.fcr31, false);
        compare("pc", 0, a.cpu.pc, b.cpu.pc, false);
        const auto words = [&](const char* name, const std::vector<std::uint8_t>& x, const std::vector<std::uint8_t>& y) {
            if (x == y) return;
            for (std::size_t i = 0; i < x.size(); i += 4) {
                std::uint32_t v = 0;
                std::uint32_t w = 0;
                std::memcpy(&v, &x[i], 4);
                std::memcpy(&w, &y[i], 4);
                compare(name, i, v, w, true);
            }
        };
        words("ram+", a.ram, b.ram);
        words("vram+", a.vram, b.vram);
        return text.substr(0, 400);
    }

    psprecomp::Runtime rt_;
    std::map<K, std::vector<std::uint32_t>> instructions_;
    std::vector<K> bodies_;
    std::vector<K> branches_;
    std::uint32_t next_ = kCode;
    int checked_ = 0;
    int skipped_ = 0;
    int failures_ = 0;
    std::uint64_t refused_ = 0;
    std::uint64_t calls_ = 0;
    std::uint64_t restarts_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    g_random.seed(argc > 1 ? static_cast<std::uint32_t>(std::atoi(argv[1])) : 2005);
#ifndef __EMSCRIPTEN__
    const auto machine = UnicornMachine::create();
    regionjit::set_arm64_machine(machine.get());
    if (!regionjit::available()) {
        std::cout << "SKIPPED: this processor is not ARM64, and BOMB2K5_UNICORN is not set\n";
        return 77;
    }
#endif
    if (!regionjit::available()) {
        std::cout << "no code can be generated here\n";
        return 1;
    }
    return Tester().run(40, 3000) ? 0 : 1;
}
