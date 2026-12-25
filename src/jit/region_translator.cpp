// SPDX-License-Identifier: MIT
#include "region_translator.hpp"

#include "psprecomp/allegrex_context.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <string>

namespace regionjit {
namespace {

using namespace wasm;
using K = psprecomp::OpcodeKind;
using Ctx = psprecomp::AllegrexContext;
using Instruction = psprecomp::DecodedInstruction;

constexpr std::size_t kMaxInstructions = 1500;  // of a region
constexpr std::uint32_t kMaxDistance = 0x4000;  // of a jump that stays in the region
constexpr std::uint32_t kLoopBudget = 4096;     // jumps back before the host gets a chance to look at the clock

// The guest registers as one file: general (0-31), HI, LO, floating point, vector lanes.
constexpr int kHi = 32;
constexpr int kLo = 33;
constexpr int kFloat = 34;
constexpr int kLane = 66;
constexpr int kRegisters = kLane + 128;

constexpr std::uint32_t kDefaultSource = 0xE4;  // VFPU prefix that changes nothing
constexpr std::uint32_t kConditionBit = 1u << 23;

std::uint32_t register_offset(int r) {
    const auto index = static_cast<std::uint32_t>(r);
    if (r < kHi) return static_cast<std::uint32_t>(offsetof(Ctx, gpr)) + index * 4;
    if (r == kHi) return static_cast<std::uint32_t>(offsetof(Ctx, hi));
    if (r == kLo) return static_cast<std::uint32_t>(offsetof(Ctx, lo));
    if (r < kLane) return static_cast<std::uint32_t>(offsetof(Ctx, fpr)) + (index - kFloat) * 4;
    return static_cast<std::uint32_t>(offsetof(Ctx, vfpu)) + (index - kLane) * 4;
}

bool is_likely(K k) {
    switch (k) {
        case K::Beql: case K::Bnel: case K::Blezl: case K::Bgtzl: case K::Bltzl: case K::Bgezl: case K::Bltzall:
        case K::Bgezall: case K::Bc1fl: case K::Bc1tl: case K::Bvfl: case K::Bvtl: return true;
        default: return false;
    }
}
bool is_vector(K k) { return (k >= K::Vpfx && k <= K::Svq) || k == K::Vfpu; }
bool is_link(K k) { return k == K::Bltzal || k == K::Bgezal || k == K::Bltzall || k == K::Bgezall; }

/// Instructions left to the interpreter's own loop, because they do more than change registers and memory.
bool stops_translation(const Instruction& d) {
    if (d.kind == K::Syscall || d.kind == K::Unsupported) return true;
    if (d.kind == K::Mtv) return (d.word & 0xFF) >= 128;  // control registers: prefixes among them
    if (d.kind == K::Mfv) return (d.word & 0xFF) >= 128 && (d.word & 0xFF) != 131;
    return false;
}

std::uint32_t branch_target(const Instruction& d, std::uint32_t pc) {
    if (d.kind == K::J || d.kind == K::Jal) return ((pc + 4) & 0xF0000000u) | (d.target << 2);
    return pc + 4 + static_cast<std::uint32_t>(static_cast<std::int32_t>(d.immediate) * 4);
}

struct Block {
    std::uint32_t pc = 0;
    std::vector<Instruction> body;
    bool has_branch = false;
    Instruction branch;
    Instruction slot;
    bool slot_stops = false;  // the slot is for the interpreter
    std::uint32_t branch_pc = 0;
    std::uint32_t next = 0;  // address after the block
};

struct Lane {  // one element of a vector operand, after its prefix
    int reg = 0;
    bool constant = false;
    float value = 0;
    bool absolute = false;
    bool negate = false;
};

class Translator {
public:
    Translator(const Environment& e, std::uint32_t entry) : e_(e), entry_(entry) {}

    Region run() {
        Region region;
        find_blocks();
        const Block& first = blocks_.at(entry_);
        if (first.body.empty() && !first.has_branch) return region;
        std::uint32_t index = 0;
        for (const auto& [pc, block] : blocks_) {
            index_[pc] = index++;
            region.blocks.push_back(pc);
        }
        count_ = index;

        budget_ = add_local(I32);
        code_.i32(kLoopBudget);
        code_.set(budget_);
        code_.begin(Loop);
        for (std::uint32_t i = 0; i < count_; ++i) code_.begin(wasm::Block);
        code_.get(0);
        code_.op(BrTable);
        code_.u32(count_ - 1);
        for (std::uint32_t i = 0; i < count_; ++i) code_.u32(i);
        for (const auto& [pc, block] : blocks_) {
            code_.op(End);
            write_block(block);
        }
        code_.op(End, Unreachable, End);

        std::vector<std::pair<std::uint32_t, Type>> groups;
        for (const Type t : locals_) {
            if (groups.empty() || groups.back().second != t) groups.emplace_back(0, t);
            ++groups.back().first;
        }
        region.function.u32(static_cast<std::uint32_t>(groups.size()));
        for (const auto& [n, t] : groups) {
            region.function.u32(n);
            region.function.u8(t);
        }
        region.function.append(code_);
        return region;
    }

private:
    // ---- finding the blocks ----

    bool stays(std::uint32_t target) const {
        const std::uint32_t distance = target > entry_ ? target - entry_ : entry_ - target;
        return distance < kMaxDistance && e_.is_code(target) && !e_.is_registered(target);
    }

    /// Successors that may be reached inside the region.
    std::vector<std::uint32_t> successors(const Block& b) const {
        std::vector<std::uint32_t> found;
        const auto add = [&](std::uint32_t pc) { if (stays(pc)) found.push_back(pc); };
        if (!b.has_branch) {
            if (!b.body.empty()) add(b.next);
            return found;
        }
        const K k = b.branch.kind;
        if (k == K::Jr) return found;
        if (k != K::Jal && k != K::Jalr) add(branch_target(b.branch, b.branch_pc));
        if (k != K::J) add(b.next);  // not taken, or back from a call
        return found;
    }

    Block read_block(std::uint32_t pc, const std::set<std::uint32_t>& leaders) const {
        Block b;
        b.pc = pc;
        for (;; pc += 4) {
            b.next = pc;
            if (pc != b.pc && (leaders.contains(pc) || e_.is_registered(pc))) return b;
            if (!e_.is_code(pc) || !e_.is_code(pc + 4)) return b;
            const Instruction d = psprecomp::decode_allegrex(e_.read_code(pc));
            if (d.has_delay_slot()) {
                const Instruction slot = psprecomp::decode_allegrex(e_.read_code(pc + 4));
                const bool stops = slot.is_control_flow() || stops_translation(slot);
                if (stops && (!is_likely(d.kind) || is_link(d.kind))) return b;
                b.slot_stops = stops;  // it runs only when the branch is taken, as "break" after a division by zero
                b.has_branch = true;
                b.branch = d;
                b.slot = slot;
                b.branch_pc = pc;
                b.next = pc + 8;
                return b;
            }
            if (stops_translation(d)) return b;
            b.body.push_back(d);
        }
    }

    void find_blocks() {
        std::set<std::uint32_t> leaders{entry_};
        std::vector<std::uint32_t> todo{entry_};
        std::size_t instructions = 0;
        while (!todo.empty()) {
            const std::uint32_t pc = todo.back();
            todo.pop_back();
            const Block b = read_block(pc, leaders);
            instructions += b.body.size() + 2;
            if (instructions > kMaxInstructions) break;
            for (const std::uint32_t next : successors(b))
                if (leaders.insert(next).second) todo.push_back(next);
        }
        for (const std::uint32_t pc : leaders) {  // again: a later leader may split an earlier block
            Block b = read_block(pc, leaders);
            if (pc == entry_ || !b.body.empty() || b.has_branch) blocks_.emplace(pc, std::move(b));
        }
    }

    // ---- locals and registers ----

    std::uint32_t add_local(Type t) {
        locals_.push_back(t);
        return static_cast<std::uint32_t>(locals_.size());  // 0 is the parameter
    }
    std::uint32_t temporary(Type t, int which) {
        const auto [it, fresh] = temporaries_.try_emplace({t, which}, 0u);
        if (fresh) it->second = add_local(t);
        return it->second;
    }

    static Type type_of(int r) { return r < kFloat ? I32 : F32; }

    void context_load(int r) {
        code_.i32(0);
        code_.memory(type_of(r) == I32 ? I32Load : F32Load, 2, e_.context + register_offset(r));
    }
    std::uint32_t local_of(int r) {
        auto& slot = register_local_[static_cast<std::size_t>(r)];
        if (slot == 0) slot = add_local(type_of(r));
        return slot;
    }
    void push(int r) {  // the register's value
        if (r == 0) {
            code_.i32(0);
            return;
        }
        const std::uint32_t local = local_of(r);
        if (!valid_[static_cast<std::size_t>(r)]) {
            context_load(r);
            code_.tee(local);
            valid_[static_cast<std::size_t>(r)] = true;
        } else {
            code_.get(local);
        }
    }
    void pop(int r) {
        if (r == 0) {
            code_.op(Drop);
            return;
        }
        code_.set(local_of(r));
        valid_[static_cast<std::size_t>(r)] = dirty_[static_cast<std::size_t>(r)] = true;
    }
    void write_back() {
        for (int r = 1; r < kRegisters; ++r) {
            if (!dirty_[static_cast<std::size_t>(r)]) continue;
            code_.i32(0);
            code_.get(local_of(r));
            code_.memory(type_of(r) == I32 ? I32Store : F32Store, 2, e_.context + register_offset(r));
            dirty_[static_cast<std::size_t>(r)] = false;
        }
    }
    void forget(int from = 0) { std::fill(valid_.begin() + from, valid_.end(), false); }

    static int gpr(std::uint32_t n) { return static_cast<int>(n); }
    static int fpr(std::uint32_t n) { return kFloat + static_cast<int>(n); }

    void control_load(std::size_t offset) {
        code_.i32(0);
        code_.memory(I32Load, 2, e_.context + static_cast<std::uint32_t>(offset));
    }
    static std::size_t vfpu_control(std::size_t n) { return offsetof(Ctx, vfpu_ctrl) + n * 4; }

    // ---- leaving a block ----

    std::uint32_t depth_of(std::uint32_t index) const { return index - current_ - 1 + nested_; }

    void leave(std::uint32_t pc) {
        code_.i32(pc | (prefixes_default() ? 0 : kPrefixPending));
        code_.op(Return);
    }

    /// Goes to a guest address: a jump inside the function when its block is there. Registers are written back.
    void go(std::uint32_t pc) {
        const auto it = index_.find(pc);
        if (it == index_.end() || !prefixes_default()) {
            leave(pc);
            return;
        }
        if (it->second > current_) {
            if (it->second != current_ + 1 || nested_ != 0) code_.br(depth_of(it->second));
            return;
        }
        code_.get(budget_);
        code_.i32(1);
        code_.op(I32Sub);
        code_.tee(budget_);
        code_.op(I32Eqz);
        code_.begin(If);
        leave(pc);
        code_.op(End);
        code_.i32(it->second);
        code_.set(0);
        code_.br(count_ - 1 - current_ + nested_);
    }

    void write_block(const Block& b) {
        current_ = index_.at(b.pc);
        nested_ = 0;
        forget();
        prefix_ = {kDefaultSource, kDefaultSource, 0};
        std::uint32_t pc = b.pc;
        for (const Instruction& d : b.body) {
            write(d, pc);
            pc += 4;
        }
        if (!b.has_branch) {
            write_back();
            store_prefixes();
            if (b.body.empty()) leave(b.pc);
            else go(b.next);
            return;
        }
        const Instruction& d = b.branch;
        if (!prefixes_default() && is_vector(b.slot.kind)) {
            // helper() may have to stop after the slot, when the branch is half done: the interpreter takes both.
            write_back();
            store_prefixes();
            leave(b.branch_pc);
            return;
        }
        const auto finish = [&](std::uint32_t target) {
            write_back();
            store_prefixes();
            go(target);
        };
        const auto link = [&](std::uint32_t r) {
            code_.i32(b.next);
            pop(gpr(r));
        };
        if (d.kind == K::J || d.kind == K::Jal) {
            if (d.kind == K::Jal) link(31);
            write(b.slot, b.branch_pc + 4);
            finish(branch_target(d, b.branch_pc));
            return;
        }
        const std::uint32_t saved = temporary(I32, 9);
        if (d.kind == K::Jr || d.kind == K::Jalr) {
            push(gpr(d.rs));
            code_.set(saved);
            if (d.kind == K::Jalr) link(d.rd == 0 ? 31 : d.rd);
            write(b.slot, b.branch_pc + 4);
            write_back();
            store_prefixes();
            code_.get(saved);
            if (!prefixes_default()) {
                code_.i32(kPrefixPending);
                code_.op(I32Or);
            }
            code_.op(Return);
            return;
        }
        if (is_link(d.kind)) link(31);
        write_condition(d);
        code_.set(saved);
        const std::uint32_t target = branch_target(d, b.branch_pc);
        if (is_likely(d.kind)) {
            write_back();
            const auto valid = valid_;
            const auto prefix = prefix_;
            code_.get(saved);
            code_.begin(If);
            ++nested_;
            if (b.slot_stops) {
                code_.i32(b.branch_pc | kPrefixPending);  // the interpreter takes the branch again, with its slot
                code_.op(Return);
            } else {
                write(b.slot, b.branch_pc + 4);
                finish(target);
            }
            --nested_;
            code_.op(End);
            valid_ = valid;
            prefix_ = prefix;
            store_prefixes();  // not before: the slot, when it runs, may consume them
            go(b.next);
            return;
        }
        write(b.slot, b.branch_pc + 4);
        write_back();
        store_prefixes();
        const auto it = index_.find(target);
        code_.get(saved);
        if (it != index_.end() && it->second > current_ && prefixes_default()) {
            code_.br_if(depth_of(it->second));
        } else {
            code_.begin(If);
            ++nested_;
            go(target);
            --nested_;
            code_.op(End);
        }
        go(b.next);
    }

    void write_condition(const Instruction& d) {
        const auto against_zero = [&](Op compare) {
            push(gpr(d.rs));
            code_.i32(0);
            code_.op(compare);
        };
        const auto bit = [&](std::size_t offset, std::uint32_t mask, bool wanted) {
            control_load(offset);
            code_.i32(mask);
            code_.op(I32And);
            if (!wanted) code_.op(I32Eqz);
        };
        switch (d.kind) {
            case K::Beq: case K::Beql: push(gpr(d.rs)); push(gpr(d.rt)); code_.op(I32Eq); break;
            case K::Bne: case K::Bnel: push(gpr(d.rs)); push(gpr(d.rt)); code_.op(I32Ne); break;
            case K::Blez: case K::Blezl: against_zero(I32LeS); break;
            case K::Bgtz: case K::Bgtzl: against_zero(I32GtS); break;
            case K::Bltz: case K::Bltzl: case K::Bltzal: case K::Bltzall: against_zero(I32LtS); break;
            case K::Bgez: case K::Bgezl: case K::Bgezal: case K::Bgezall: against_zero(I32GeS); break;
            case K::Bc1f: case K::Bc1fl: bit(offsetof(Ctx, fcr31), kConditionBit, false); break;
            case K::Bc1t: case K::Bc1tl: bit(offsetof(Ctx, fcr31), kConditionBit, true); break;
            case K::Bvf: case K::Bvfl: bit(vfpu_control(3), 1u << ((d.word >> 18) & 7), false); break;
            default: bit(vfpu_control(3), 1u << ((d.word >> 18) & 7), true); break;  // Bvt, Bvtl
        }
    }

    // ---- memory ----

    /// Leaves the full address in a local and the place in WebAssembly's memory in another.
    void address(const Instruction& d, std::int32_t offset) {
        push(gpr(d.rs));
        if (offset != 0) {
            code_.i32(static_cast<std::uint32_t>(offset));
            code_.op(I32Add);
        }
        code_.tee(temporary(I32, 0));
        code_.i32(0x1FFFFFFF);  // the uncached mirror is the same memory
        code_.op(I32And);
        code_.i32(0x08000000);
        code_.op(I32Sub);
        code_.set(temporary(I32, 1));
    }
    void in_ram(std::uint32_t bytes) {
        code_.get(temporary(I32, 1));
        code_.i32(e_.ram_size - bytes);
        code_.op(I32LeU);
    }
    void slow(Slow kind) {  // on the stack: address, value
        const std::uint32_t value = temporary(I32, 2);
        const std::uint32_t at = temporary(I32, 3);
        code_.set(value);
        code_.set(at);
        code_.i32(static_cast<std::uint32_t>(kind));
        code_.get(at);
        code_.get(value);
        code_.op(Call);
        code_.u32(1);
    }
    /// Pushes the loaded value. `delta`: for the other words of a vector.
    void load(Op access, Slow kind, std::uint32_t bytes, std::uint32_t align, bool as_float = false, std::uint32_t delta = 0) {
        in_ram(bytes + delta);
        code_.begin(If, as_float ? F32 : I32);
        code_.get(temporary(I32, 1));
        code_.memory(access, align, e_.ram + delta);
        code_.op(Else);
        code_.get(temporary(I32, 0));
        if (delta != 0) {
            code_.i32(delta);
            code_.op(I32Add);
        }
        code_.i32(0);
        slow(kind);
        if (access == I32Load8S) code_.op(I32Extend8S);
        if (access == I32Load16S) code_.op(I32Extend16S);
        if (as_float) code_.op(F32ReinterpretI32);
        code_.op(End);
    }
    void store(Op access, Slow kind, std::uint32_t bytes, std::uint32_t align, int r, std::uint32_t delta = 0) {
        const bool as_float = type_of(r) == F32;
        push(r);  // now: the two branches below must not differ in what they load
        code_.op(Drop);
        in_ram(bytes + delta);
        code_.begin(If);
        code_.get(temporary(I32, 1));
        push(r);
        code_.memory(access, align, e_.ram + delta);
        code_.op(Else);
        code_.get(temporary(I32, 0));
        if (delta != 0) {
            code_.i32(delta);
            code_.op(I32Add);
        }
        push(r);
        if (as_float) code_.op(I32ReinterpretF32);
        slow(kind);
        code_.op(Drop, End);
    }

    // ---- vectors ----

    static std::uint32_t length_of(std::uint32_t w) { return (((w >> 7) & 1) | (((w >> 15) & 1) << 1)) + 1; }
    static int lane(std::uint32_t reg, std::uint32_t length, std::uint32_t i) {
        return kLane + static_cast<int>(Ctx::vfpu_vector_lane_index(reg, length, i));
    }
    static int cell(std::uint32_t reg, std::uint32_t side, std::uint32_t j, std::uint32_t i) {  // of a matrix
        const std::uint32_t base = ((reg >> 2) & 7) * 16;
        const std::uint32_t column = reg & 3;
        const bool transpose = side != 1 && ((reg >> 5) & 1) != 0;
        const std::uint32_t row = side == 1 ? (reg >> 5) & 3 : side == 3 ? (reg >> 6) & 1 : (reg >> 5) & 2;
        const std::uint32_t at = transpose ? ((row + i) & 3) * 4 + ((column + j) & 3) : ((column + j) & 3) * 4 + ((row + i) & 3);
        return kLane + static_cast<int>(base + at);
    }

    bool prefixes_default() const { return prefix_[0] == kDefaultSource && prefix_[1] == kDefaultSource && prefix_[2] == 0; }
    void eat_prefixes() { prefix_ = {kDefaultSource, kDefaultSource, 0}; }
    /// Prefixes live only in the translator: whoever else reads them needs them in the context.
    void store_prefixes() {
        if (prefixes_default()) return;
        for (std::size_t i = 0; i < 3; ++i) {
            code_.i32(0);
            code_.i32(prefix_[i]);
            code_.memory(I32Store, 2, e_.context + static_cast<std::uint32_t>(vfpu_control(i)));
        }
    }

    /// A source operand of `length` elements seen as `view`: the missing ones are 0 unless the prefix says otherwise.
    std::array<Lane, 4> source(std::uint32_t reg, std::uint32_t length, std::uint32_t prefix, std::uint32_t view) const {
        static constexpr float kConstants[8] = {0.0f, 1.0f, 2.0f, 0.5f, 3.0f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f};
        std::array<Lane, 4> result{};
        for (std::uint32_t i = 0; i < 4; ++i) {
            Lane& l = result[i];
            const std::uint32_t from = i < view ? (prefix >> (i * 2)) & 3 : i;
            const bool absolute = i < view && ((prefix >> (8 + i)) & 1) != 0;
            l.negate = i < view && ((prefix >> (16 + i)) & 1) != 0;
            if (i < view && ((prefix >> (12 + i)) & 1) != 0) {
                l.constant = true;
                l.value = kConstants[from + (absolute ? 4 : 0)];
            } else if (from >= length) {
                l.constant = true;
            } else {
                l.reg = lane(reg, length, from);
                l.absolute = absolute;
            }
        }
        return result;
    }
    void push(const Lane& l) {
        if (l.constant) {
            code_.f32(l.negate ? -l.value : l.value);
            return;
        }
        push(l.reg);
        if (l.absolute) code_.op(F32Abs);
        if (l.negate) code_.op(F32Neg);
    }
    /// Pops `length` elements, the last one on top, applying the destination prefix.
    void pop_vector(std::uint32_t reg, std::uint32_t length) {
        for (std::uint32_t i = length; i-- > 0;) {
            const std::uint32_t saturate = (prefix_[2] >> (i * 2)) & 3;
            if (((prefix_[2] >> (8 + i)) & 1) != 0) {
                code_.op(Drop);
                continue;
            }
            if (saturate == 1 || saturate == 3) clamp(saturate == 1 ? 0.0f : -1.0f);
            pop(lane(reg, length, i));
        }
        eat_prefixes();
    }
    void clamp(float low) {  // not a number becomes `low`, and -0 stays
        const std::uint32_t x = temporary(F32, 0);
        code_.set(x);
        code_.get(x); code_.f32(low); code_.get(x); code_.f32(low); code_.op(F32Ge, Select); code_.set(x);
        code_.get(x); code_.f32(1.0f); code_.get(x); code_.f32(1.0f); code_.op(F32Lt, Select);
    }
    void sum_of_products(const std::array<Lane, 4>& a, const std::array<Lane, 4>& b, std::uint32_t n) {
        code_.f32(0.0f);
        for (std::uint32_t i = 0; i < n; ++i) {
            push(a[i]);
            push(b[i]);
            code_.op(F32Mul, F32Add);
        }
    }

    /// True when the vector instruction has been translated.
    bool write_vector(const Instruction& d) {
        const std::uint32_t w = d.word;
        const std::uint32_t n = length_of(w);
        const std::uint32_t vd = w & 0x7F;
        const std::uint32_t vs = (w >> 8) & 0x7F;
        const std::uint32_t vt = (w >> 16) & 0x7F;
        const std::uint32_t sub = (w >> 16) & 31;
        const auto constant = [&](float v) { for (std::uint32_t i = 0; i < n; ++i) code_.f32(v); };
        const auto vector_address = [&] { address(d, static_cast<std::int16_t>(w & 0xFFFC)); };
        const std::uint32_t quad = ((w >> 16) & 0x1F) | ((w & 1) << 5);
        const int scalar = lane(((w >> 16) & 0x1F) | ((w & 3) << 5), 1, 0);
        switch (d.kind) {
            case K::Vpfx: {
                const std::uint32_t which = (w >> 24) & 3;
                if (which == 3) return false;
                prefix_[which] = which == 2 ? w & 0xFFF : w & 0xFFFFF;
                return true;
            }
            case K::Mtv:
                push(gpr(d.rt));
                code_.op(F32ReinterpretI32);
                pop(lane(w & 0x7F, 1, 0));
                return true;
            case K::Mfv:
                if ((w & 0xFF) >= 128) {
                    control_load(vfpu_control(3));
                } else {
                    push(lane(w & 0x7F, 1, 0));
                    code_.op(I32ReinterpretF32);
                }
                pop(gpr(d.rt));
                return true;
            case K::Lvs:
                vector_address();
                load(F32Load, Slow::Load32, 4, 2, true);
                pop(scalar);
                return true;
            case K::Svs:
                vector_address();
                store(F32Store, Slow::Store32, 4, 2, scalar);
                return true;
            case K::Lvq:
                vector_address();
                for (std::uint32_t i = 0; i < 4; ++i) {
                    load(F32Load, Slow::Load32, 4, 2, true, i * 4);
                    pop(lane(quad, 4, i));
                }
                return true;
            case K::Svq:
                vector_address();
                for (std::uint32_t i = 0; i < 4; ++i) store(F32Store, Slow::Store32, 4, 2, lane(quad, 4, i), i * 4);
                return true;
            case K::Viim:
                code_.f32(static_cast<float>(static_cast<std::int16_t>(w & 0xFFFF)));
                pop_vector(vt, 1);
                return true;
            case K::VfpuVectorInit:
                constant(sub == 7 ? 1.0f : 0.0f);
                pop_vector(vd, n);
                return true;
            case K::Vidt:
                for (std::uint32_t i = 0; i < n; ++i) code_.f32(i == (vd & (n >= 3 ? 3u : 1u)) ? 1.0f : 0.0f);
                pop_vector(vd, n);
                return true;
            case K::VfpuVec3: {
                const std::uint32_t operation = (w >> 26) == 0x19 ? 2 : (w >> 23) & 7;
                const auto a = source(vs, n, prefix_[0], n);
                const auto b = source(vt, n, prefix_[1], n);
                for (std::uint32_t i = 0; i < n; ++i) {
                    push(a[i]);
                    push(b[i]);
                    code_.op(operation == 0 ? F32Add : operation == 1 ? F32Sub : operation == 2 ? F32Mul : F32Div);
                }
                pop_vector(vd, n);
                return true;
            }
            case K::Vscl: {
                const auto a = source(vs, n, prefix_[0], n);
                auto b = source(vt, 1, prefix_[1] & ~0xFFu, 4);
                for (std::uint32_t i = 0; i < n; ++i) {
                    push(a[i]);
                    push(b[i]);
                    code_.op(F32Mul);
                }
                pop_vector(vd, n);
                return true;
            }
            case K::Vdot:
                sum_of_products(source(vs, n, prefix_[0], 4), source(vt, n, prefix_[1], 4), prefixes_default() ? n : 4);
                pop_vector(vd, 1);
                return true;
            case K::VfpuUnary: {
                if (sub > 5 && sub != 16 && sub != 17 && sub != 22 && sub != 24) return false;
                if (sub == 3) return false;
                const auto a = source(vs, n, prefix_[0], n);
                for (std::uint32_t i = 0; i < n; ++i) {
                    if (sub == 16 || sub == 17) code_.f32(1.0f);
                    if (sub == 24) code_.f32(-1.0f);
                    push(a[i]);
                    if (sub == 1) code_.op(F32Abs);
                    if (sub == 2) code_.op(F32Neg);
                    if (sub == 4 || sub == 5) limit(sub == 4);
                    if (sub == 17 || sub == 22) code_.op(F32Sqrt);
                    if (sub == 22) code_.op(F32Abs);
                    if (sub == 16 || sub == 17 || sub == 24) code_.op(F32Div);
                }
                pop_vector(vd, n);
                return true;
            }
            default: break;
        }
        if (!prefixes_default()) return false;
        switch (d.kind) {
            case K::Vmmov:
                for (std::uint32_t i = 0; i < n * n; ++i) push(cell(vs, n, i / n, i % n));
                for (std::uint32_t i = n * n; i-- > 0;) pop(cell(vd, n, i / n, i % n));
                return true;
            case K::VmidT: case K::VfpuMatrixInit: {
                const std::uint32_t operation = d.kind == K::VmidT ? 3 : (w >> 16) & 15;
                if (operation != 3 && operation != 6 && operation != 7) return false;
                for (std::uint32_t i = 0; i < n * n; ++i) {
                    code_.f32(operation == 7 || (operation == 3 && i / n == i % n) ? 1.0f : 0.0f);
                    pop(cell(vd, n, i / n, i % n));
                }
                return true;
            }
            case K::Vmmul:
                for (std::uint32_t a = 0; a < n; ++a) {
                    for (std::uint32_t b = 0; b < n; ++b) {
                        code_.f32(0.0f);
                        for (std::uint32_t c = 0; c < n; ++c) {
                            push(cell(vs, n, b, c));
                            push(cell(vt, n, a, c));
                            code_.op(F32Mul, F32Add);
                        }
                    }
                }
                for (std::uint32_t i = n * n; i-- > 0;) pop(cell(vd, n, i / n, i % n));
                return true;
            case K::Vtfm: {
                const std::uint32_t side = ((w >> 23) & 3) + 1;
                for (std::uint32_t row = 0; row < side; ++row) {
                    code_.f32(0.0f);
                    for (std::uint32_t c = 0; c < side; ++c) {
                        push(cell(vs, side, row, c));
                        if (c < n) push(lane(vt, side, c));
                        else code_.f32(c == side - 1 ? 1.0f : 0.0f);
                        code_.op(F32Mul, F32Add);
                    }
                }
                pop_vector(vd, side);
                return true;
            }
            default: return false;
        }
    }
    void limit(bool from_zero) {  // vsat0, vsat1: these keep what is not a number
        const std::uint32_t x = temporary(F32, 0);
        const float low = from_zero ? 0.0f : -1.0f;
        code_.set(x);
        code_.f32(low);
        code_.f32(1.0f); code_.get(x); code_.get(x); code_.f32(1.0f); code_.op(F32Gt, Select);
        code_.get(x); code_.f32(low); code_.op(from_zero ? F32Le : F32Lt, Select);
    }

    // ---- everything else ----

    void helper(const Instruction& d, std::uint32_t pc) {
        const bool vector = is_vector(d.kind);  // leaves the other registers alone
        const bool had_prefix = !prefixes_default();
        write_back();
        if (vector) store_prefixes();  // otherwise they stay only here, or nobody would clear them
        code_.i32(e_.keep(d));
        code_.i32(pc);
        code_.op(Call);
        code_.u32(0);
        code_.op(I32Eqz);
        code_.begin(If);
        code_.i32(pc | kFailed);
        code_.op(Return, End);
        forget(vector ? kLane : 0);
        if (!vector) return;  // the prefixes wait for the next vector instruction
        eat_prefixes();
        if (!had_prefix) return;
        // Nearly every vector instruction consumes the prefixes. If this one did not, the interpreter goes on.
        code_.i32(0);
        for (std::size_t i = 0; i < 3; ++i) {
            control_load(vfpu_control(i));
            code_.i32(prefix_[i]);
            code_.op(I32Xor, I32Or);
        }
        code_.begin(If);
        code_.i32((pc + 4) | kPrefixPending);
        code_.op(Return, End);
    }

    void write(const Instruction& d, std::uint32_t pc) {
        const int rs = gpr(d.rs);
        const int rt = gpr(d.rt);
        const int rd = gpr(d.rd);
        const std::uint32_t imm = static_cast<std::uint32_t>(static_cast<std::int32_t>(d.immediate));
        const std::uint32_t uimm = imm & 0xFFFF;
        const int fs = fpr(d.rd);
        const int ft = fpr(d.rt);
        const int fd = fpr(d.sa);
        const auto with_constant = [&](int from, std::uint32_t v, Op o, int to) { push(from); code_.i32(v); code_.op(o); pop(to); };
        const auto two = [&](int a, int b, Op o, int to) { push(a); push(b); code_.op(o); pop(to); };
        const auto load_to = [&](int to, Op access, Slow kind, std::uint32_t bytes, std::uint32_t align) {
            address(d, d.immediate);
            load(access, kind, bytes, align, type_of(to) == F32);
            pop(to);
        };
        const auto store_from = [&](int from, Op access, Slow kind, std::uint32_t bytes, std::uint32_t align) {
            address(d, d.immediate);
            store(access, kind, bytes, align, from);
        };
        const auto odd = [&](Slow kind, bool loads) {  // parts of words that are not aligned
            push(rs);
            code_.i32(imm);
            code_.op(I32Add);
            push(rt);
            slow(kind);
            if (loads) pop(rt);
            else code_.op(Drop);
        };
        const auto multiply = [&](Op extend) {
            const std::uint32_t product = temporary(I64, 0);
            push(rs); code_.op(extend);
            push(rt); code_.op(extend, I64Mul); code_.tee(product);
            code_.op(I32WrapI64); pop(kLo);
            code_.get(product); code_.op(I64Const); code_.s32(32); code_.op(I64ShrU, I32WrapI64); pop(kHi);
        };
        const auto to_word = [&] {  // truncates; not a number gives the largest word
            const std::uint32_t x = temporary(F32, 0);
            code_.tee(x);
            code_.u8(0xFC); code_.u32(0);  // i32.trunc_sat_f32_s
            code_.i32(0x7FFFFFFF);
            code_.get(x); code_.get(x); code_.op(F32Eq, Select, F32ReinterpretI32);
            pop(fd);
        };
        switch (d.kind) {
            case K::Nop: case K::Cache: case K::Sync: return;
            case K::Vflush:
                if ((d.word & 0xFFFF0000u) != 0xFFFF0000u) {
                    if (!prefixes_default()) eat_prefixes();
                }
                return;
            case K::Addiu: with_constant(rs, imm, I32Add, rt); return;
            case K::Slti: with_constant(rs, imm, I32LtS, rt); return;
            case K::Sltiu: with_constant(rs, imm, I32LtU, rt); return;
            case K::Andi: with_constant(rs, uimm, I32And, rt); return;
            case K::Ori: with_constant(rs, uimm, I32Or, rt); return;
            case K::Xori: with_constant(rs, uimm, I32Xor, rt); return;
            case K::Lui: code_.i32(uimm << 16); pop(rt); return;
            case K::Addu: two(rs, rt, I32Add, rd); return;
            case K::Subu: two(rs, rt, I32Sub, rd); return;
            case K::And: two(rs, rt, I32And, rd); return;
            case K::Or: two(rs, rt, I32Or, rd); return;
            case K::Xor: two(rs, rt, I32Xor, rd); return;
            case K::Nor: push(rs); push(rt); code_.op(I32Or); code_.i32(0xFFFFFFFF); code_.op(I32Xor); pop(rd); return;
            case K::Slt: two(rs, rt, I32LtS, rd); return;
            case K::Sltu: two(rs, rt, I32LtU, rd); return;
            case K::Max: case K::Min:
                push(rs); push(rt); push(rs); push(rt); code_.op(d.kind == K::Max ? I32GtS : I32LtS, Select); pop(rd);
                return;
            case K::Movz: push(rd); push(rs); push(rt); code_.op(Select); pop(rd); return;
            case K::Movn: push(rs); push(rd); push(rt); code_.op(Select); pop(rd); return;
            case K::Sll: with_constant(rt, d.sa, I32Shl, rd); return;
            case K::Srl: with_constant(rt, d.sa, I32ShrU, rd); return;
            case K::Sra: with_constant(rt, d.sa, I32ShrS, rd); return;
            case K::Rotr: with_constant(rt, d.sa, I32Rotr, rd); return;
            case K::Sllv: two(rt, rs, I32Shl, rd); return;  // WebAssembly also uses only the low 5 bits
            case K::Srlv: two(rt, rs, I32ShrU, rd); return;
            case K::Srav: two(rt, rs, I32ShrS, rd); return;
            case K::Rotrv: two(rt, rs, I32Rotr, rd); return;
            case K::Clz: push(rs); code_.op(I32Clz); pop(rd); return;
            case K::Clo: push(rs); code_.i32(0xFFFFFFFF); code_.op(I32Xor, I32Clz); pop(rd); return;
            case K::Seb: push(rt); code_.op(I32Extend8S); pop(rd); return;
            case K::Seh: push(rt); code_.op(I32Extend16S); pop(rd); return;
            case K::Ext: {
                const std::uint32_t size = d.rd + 1;
                push(rs);
                code_.i32(d.sa);
                code_.op(I32ShrU);
                code_.i32(size >= 32 ? 0xFFFFFFFFu : (1u << size) - 1);
                code_.op(I32And);
                pop(rt);
                return;
            }
            case K::Ins: {
                const std::uint32_t size = d.rd >= d.sa ? d.rd - d.sa + 1 : 1;  // the second is not valid: as the interpreter
                const std::uint32_t mask = size >= 32 ? 0xFFFFFFFFu : (1u << size) - 1;
                push(rt); code_.i32(~(mask << d.sa)); code_.op(I32And);
                push(rs); code_.i32(mask); code_.op(I32And); code_.i32(d.sa); code_.op(I32Shl, I32Or);
                pop(rt);
                return;
            }
            case K::Wsbh:
                push(rt); code_.i32(0x00FF00FF); code_.op(I32And); code_.i32(8); code_.op(I32Shl);
                push(rt); code_.i32(8); code_.op(I32ShrU); code_.i32(0x00FF00FF); code_.op(I32And, I32Or);
                pop(rd);
                return;
            case K::Lw: load_to(rt, I32Load, Slow::Load32, 4, 2); return;
            case K::Lh: load_to(rt, I32Load16S, Slow::Load16, 2, 1); return;
            case K::Lhu: load_to(rt, I32Load16U, Slow::Load16, 2, 1); return;
            case K::Lb: load_to(rt, I32Load8S, Slow::Load8, 1, 0); return;
            case K::Lbu: load_to(rt, I32Load8U, Slow::Load8, 1, 0); return;
            case K::Lwc1: load_to(ft, F32Load, Slow::Load32, 4, 2); return;
            case K::Sw: store_from(rt, I32Store, Slow::Store32, 4, 2); return;
            case K::Sh: store_from(rt, I32Store16, Slow::Store16, 2, 1); return;
            case K::Sb: store_from(rt, I32Store8, Slow::Store8, 1, 0); return;
            case K::Swc1: store_from(ft, F32Store, Slow::Store32, 4, 2); return;
            case K::Lwl: odd(Slow::LoadLeft, true); return;
            case K::Lwr: odd(Slow::LoadRight, true); return;
            case K::Swl: odd(Slow::StoreLeft, false); return;
            case K::Swr: odd(Slow::StoreRight, false); return;
            case K::Mfhi: push(kHi); pop(rd); return;
            case K::Mflo: push(kLo); pop(rd); return;
            case K::Mthi: push(rs); pop(kHi); return;
            case K::Mtlo: push(rs); pop(kLo); return;
            case K::Mult: multiply(I64ExtendI32S); return;
            case K::Multu: multiply(I64ExtendI32U); return;
            case K::Divu: divide(rs, rt, false); return;
            case K::Div: divide(rs, rt, true); return;
            case K::Mfc1: push(fs); code_.op(I32ReinterpretF32); pop(rt); return;
            case K::Mtc1: push(rt); code_.op(F32ReinterpretI32); pop(fs); return;
            case K::AddS: two(fs, ft, F32Add, fd); return;
            case K::SubS: two(fs, ft, F32Sub, fd); return;
            case K::DivS: two(fs, ft, F32Div, fd); return;
            case K::MulS: {  // infinity * 0 gives the PSP's own not-a-number
                const std::uint32_t x = temporary(F32, 0);
                push(fs); push(ft); code_.op(F32Mul); code_.tee(x);
                code_.get(x); code_.op(F32Ne);
                code_.begin(If);
                code_.get(x); code_.op(F32Const); code_.bits(0x7FC00000);
                push(fs); push(fs); code_.op(F32Ne); push(ft); push(ft); code_.op(F32Ne, I32Or, Select); code_.set(x);
                code_.op(End);
                code_.get(x);
                pop(fd);
                return;
            }
            case K::SqrtS: push(fs); code_.op(F32Sqrt); pop(fd); return;
            case K::AbsS: push(fs); code_.op(F32Abs); pop(fd); return;
            case K::NegS: push(fs); code_.op(F32Neg); pop(fd); return;
            case K::MovS: push(fs); pop(fd); return;
            case K::CvtSW: push(fs); code_.op(I32ReinterpretF32, F32ConvertI32S); pop(fd); return;
            case K::TruncWS: push(fs); to_word(); return;
            case K::CeilWS: push(fs); code_.op(F32Ceil); to_word(); return;
            case K::FloorWS: push(fs); code_.op(F32Floor); to_word(); return;
            case K::CvtWS: {  // the rounding mode is in the control register
                const std::uint32_t x = temporary(F32, 1);
                push(fs);
                code_.set(x);
                control_load(offsetof(Ctx, fcr31)); code_.i32(3); code_.op(I32And);
                code_.begin(If, F32);
                code_.get(x); code_.op(I32ReinterpretF32); code_.i32(0); slow(Slow::FloatToWord); code_.op(F32ReinterpretI32);
                code_.op(Else);
                code_.get(x); code_.op(F32Nearest); code_.u8(0xFC); code_.u32(0);
                code_.i32(0x7FFFFFFF); code_.get(x); code_.get(x); code_.op(F32Eq, Select, F32ReinterpretI32);
                code_.op(End);
                pop(fd);
                return;
            }
            case K::FpuCompare: {
                const std::uint32_t c = d.word & 0xF;
                code_.i32(0);  // address of the store
                control_load(offsetof(Ctx, fcr31)); code_.i32(~kConditionBit); code_.op(I32And);
                code_.i32(0);
                if ((c & 1) != 0) { push(fs); push(fs); code_.op(F32Ne); push(ft); push(ft); code_.op(F32Ne, I32Or, I32Or); }
                if ((c & 2) != 0) { push(fs); push(ft); code_.op(F32Eq, I32Or); }
                if ((c & 4) != 0) { push(fs); push(ft); code_.op(F32Lt, I32Or); }
                code_.i32(23); code_.op(I32Shl, I32Or);
                code_.memory(I32Store, 2, e_.context + static_cast<std::uint32_t>(offsetof(Ctx, fcr31)));
                return;
            }
            default: break;
        }
        if (write_vector(d)) return;
        helper(d, pc);
    }

    void divide(int rs, int rt, bool is_signed) {
        const std::uint32_t low = temporary(I32, 4);
        const std::uint32_t high = temporary(I32, 5);
        push(rs); code_.op(Drop);  // loaded before the branches
        push(rt);
        code_.op(I32Eqz);
        code_.begin(If);
        if (is_signed) { code_.i32(0xFFFFFFFF); code_.i32(1); push(rs); code_.i32(0); code_.op(I32GeS, Select); }
        else code_.i32(0xFFFFFFFF);
        code_.set(low);
        push(rs); code_.set(high);
        code_.op(Else);
        if (is_signed) {
            push(rs); code_.i32(0x80000000u); code_.op(I32Eq); push(rt); code_.i32(0xFFFFFFFF); code_.op(I32Eq, I32And);
            code_.begin(If);
            code_.i32(0x80000000u); code_.set(low); code_.i32(0); code_.set(high);
            code_.op(Else);
        }
        push(rs); push(rt); code_.op(is_signed ? I32DivS : I32DivU); code_.set(low);
        push(rs); push(rt); code_.op(is_signed ? I32RemS : I32RemU); code_.set(high);
        if (is_signed) code_.op(End);
        code_.op(End);
        code_.get(low); pop(kLo);
        code_.get(high); pop(kHi);
    }

    const Environment& e_;
    std::uint32_t entry_;
    std::map<std::uint32_t, Block> blocks_;
    std::map<std::uint32_t, std::uint32_t> index_;
    std::uint32_t count_ = 0;
    Bytes code_;
    std::vector<Type> locals_;
    std::map<std::pair<Type, int>, std::uint32_t> temporaries_;
    std::array<std::uint32_t, kRegisters> register_local_{};
    std::uint32_t budget_ = 0;
    // Inside the block being written:
    std::uint32_t current_ = 0;
    std::uint32_t nested_ = 0;  // open `if`s
    std::array<bool, kRegisters> valid_{};
    std::array<bool, kRegisters> dirty_{};
    std::array<std::uint32_t, 3> prefix_{kDefaultSource, kDefaultSource, 0};
};

}  // namespace

Region translate(const Environment& environment, std::uint32_t entry) { return Translator(environment, entry).run(); }

std::vector<std::uint8_t> make_module(const std::vector<Region>& regions, std::uint32_t memory_pages, bool shared) {
    const auto count = static_cast<std::uint32_t>(regions.size());
    Bytes module;
    module.bits(0x6D736100);
    module.bits(1);
    Bytes types;
    types.u32(3);
    for (std::uint32_t parameters = 1; parameters <= 3; ++parameters) {
        types.u8(0x60);
        types.u32(parameters);
        for (std::uint32_t i = 0; i < parameters; ++i) types.u8(I32);
        types.u32(1);
        types.u8(I32);
    }
    module.section(1, types);
    Bytes imports;
    imports.u32(3);
    imports.name("e"); imports.name("m"); imports.u8(2);
    imports.u8(shared ? 3 : 0);
    imports.u32(memory_pages);
    if (shared) imports.u32(memory_pages);
    imports.name("e"); imports.name("o"); imports.u8(0); imports.u32(1);
    imports.name("e"); imports.name("s"); imports.u8(0); imports.u32(2);
    module.section(2, imports);
    Bytes functions;
    functions.u32(count);
    for (std::uint32_t i = 0; i < count; ++i) functions.u32(0);
    module.section(3, functions);
    Bytes exports;
    exports.u32(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        exports.name(std::to_string(i));
        exports.u8(0);
        exports.u32(i + 2);  // after the two imported functions
    }
    module.section(7, exports);
    Bytes code;
    code.u32(count);
    for (const Region& r : regions) code.sized(r.function);
    module.section(10, code);
    return std::move(module.data);
}

}  // namespace regionjit
