// SPDX-License-Identifier: MIT
#include "arm64_compiler.hpp"

#include "wasm_writer.hpp"

#include <algorithm>
#include <bit>
#include <map>
#include <optional>
#include <stdexcept>

namespace regionjit::arm64 {
namespace {

using Word = std::uint32_t;

// Registers of the generated code. x18 belongs to the system, x16 and x17 are for one instruction at a time.
constexpr int kLinks = 29;
constexpr int kContext = 28;
constexpr int kRam = 27;
constexpr int kEntries = 26;
constexpr int kDispatches = 25;
constexpr int kBudget = 24;
constexpr int kRamBase = 23;  // holds 0x08000000
constexpr int kRamLast = 22;  // holds the RAM's size - 4
constexpr int kScratch = 16;
constexpr int kScratch2 = 17;
constexpr int kSp = 31;
constexpr int kZero = 31;
constexpr int kFloatScratch = 14;
constexpr int kFloatScratch2 = 15;
constexpr int kTemporaries = 8;        // w0-w7
constexpr int kFloatTemporaries = 14;  // s0-s13
constexpr std::array kHomes{8, 9, 10, 11, 12, 13, 14, 15, 19, 20, 21};
constexpr int kFirstFloatHome = 16;    // s16-s31
constexpr int kFloatHomes = 16;
constexpr Word kFrame = 4096;          // bytes; each value kept there takes 8
constexpr Word kSlots = kFrame / 8;

constexpr Word kGuestRam = 0x08000000;

enum Cond : Word { EQ = 0, NE = 1, HS = 2, LO = 3, MI = 4, HI = 8, LS = 9, GE = 10, LT = 11, GT = 12, LE = 13 };

struct Refused : std::runtime_error { using std::runtime_error::runtime_error; };

constexpr Word r(int n) { return static_cast<Word>(n); }
constexpr Word three(Word op, int d, int n, int m) { return op | r(m) << 16 | r(n) << 5 | r(d); }
constexpr Word two(Word op, int d, int n) { return op | r(n) << 5 | r(d); }

/// Field of the "bitmask immediate" of and, orr and eor. Nothing: this value has none.
std::optional<Word> logical(Word value) {
    if (value == 0 || value == 0xFFFFFFFFu) return {};
    for (Word size = 2; size <= 32; size *= 2) {
        const Word mask = size == 32 ? 0xFFFFFFFFu : (1u << size) - 1;
        const Word element = value & mask;
        bool repeats = true;
        for (Word at = size; at < 32; at += size) repeats = repeats && ((value >> at) & mask) == element;
        if (!repeats) continue;
        const Word ones = static_cast<Word>(std::popcount(element));
        const Word run = (1u << ones) - 1;  // ones < size: a full element was found at a smaller size
        for (Word turn = 0; turn < size; ++turn) {
            const Word turned = turn == 0 ? run : ((run >> turn) | (run << (size - turn))) & mask;
            if (turned == element) return turn << 16 | ((~(size * 2 - 1) & 0x3F) | (ones - 1)) << 10;
        }
        return {};
    }
    return {};
}

std::optional<Word> float_immediate(Word bits) {
    if ((bits & 0x7FFFF) != 0) return {};
    const Word e = (bits >> 25) & 0x3F;
    if (e != 0x20 && e != 0x1F) return {};
    return ((bits >> 24) & 0x80) | ((bits >> 19) & 0x7F);
}

void move_constant(std::vector<Word>& out, int d, Word v) {
    if (v >> 16 == 0) out.push_back(0x52800000 | v << 5 | r(d));
    else if ((v & 0xFFFF) == 0) out.push_back(0x52A00000 | (v >> 16) << 5 | r(d));
    else if (~v >> 16 == 0) out.push_back(0x12800000 | (~v & 0xFFFF) << 5 | r(d));
    else if (const auto field = logical(v)) out.push_back(0x32000000 | *field | r(kZero) << 5 | r(d));
    else {
        out.push_back(0x52800000 | (v & 0xFFFF) << 5 | r(d));
        out.push_back(0x72A00000 | (v >> 16) << 5 | r(d));
    }
}

struct Op {
    Word code = 0;  // 0xFC: i32.trunc_sat_f32_s
    Word a = 0;     // index, constant, depth, type of a block
    Word b = 0;     // offset
    std::size_t other = 0;  // `if`: its `else`, or its `end`
    std::size_t end = 0;
};

struct Item {
    enum Kind { Constant, FloatConstant, Local, Register, FloatRegister, Slot, FloatSlot, Flags } kind = Constant;
    Word value = 0;  // constant, local, register, or condition
    [[nodiscard]] bool is(Kind k) const { return kind == k; }
};

struct Home {
    bool is_float = false;
    bool wide = false;  // 64 bits
    int reg = -1;       // -1: in the frame
    Word slot = 0;
};

class Compiler {
public:
    Compiler(const std::vector<std::uint8_t>& bytes, std::size_t blocks, Word ram_size, const Stubs& stubs, Word position)
        : bytes_(bytes), blocks_(blocks), ram_size_(ram_size), stubs_(stubs), position_(position) {}

    Compiled run() {
        read_locals();
        read_ops();
        block_labels_.resize(blocks_);
        for (int& label : block_labels_) label = new_label();
        choose_homes(0);
        for (at_ = 0; at_ < ops_.size(); ++at_) step();
        Compiled result;
        for (const int label : block_labels_) {  // where the others enter a block: they do not set the budget
            result.entries.push_back(static_cast<Word>(hot_.size()));
            move_constant(hot_, kBudget, budget_);
            jump(label);
        }
        resolve();
        result.code = std::move(hot_);
        return result;
    }

private:
    // ---- reading ----

    std::uint8_t byte() {
        if (read_ >= bytes_.size()) throw Refused("cut short");
        return bytes_[read_++];
    }
    Word unsigned_number() {
        Word v = 0;
        for (Word shift = 0;; shift += 7) {
            const Word b = byte();
            v |= (b & 0x7F) << shift;
            if ((b & 0x80) == 0) return v;
        }
    }
    Word signed_number() {
        Word v = 0;
        for (Word shift = 0;;) {
            const Word b = byte();
            v |= (b & 0x7F) << shift;
            shift += 7;
            if ((b & 0x80) != 0) continue;
            if (shift < 32 && (b & 0x40) != 0) v |= ~0u << shift;
            return v;
        }
    }

    void read_locals() {
        locals_.push_back({});  // the parameter: never used, see step()
        for (Word groups = unsigned_number(); groups > 0; --groups) {
            const Word n = unsigned_number();
            const std::uint8_t type = byte();
            for (Word i = 0; i < n; ++i) {
                Home h;
                h.is_float = type == wasm::F32;
                h.wide = type == wasm::I64;
                h.slot = static_cast<Word>(locals_.size());
                locals_.push_back(h);
            }
        }
        if (locals_.size() + 64 > kSlots) throw Refused("too many locals");
    }

    void read_ops() {
        std::vector<std::size_t> open;
        while (read_ < bytes_.size()) {
            Op o;
            o.code = byte();
            switch (o.code) {
                case wasm::Block: case wasm::Loop: case wasm::If:
                    o.a = byte();
                    open.push_back(ops_.size());
                    break;
                case wasm::Else: ops_.at(open.back()).other = ops_.size(); break;
                case wasm::End: {
                    if (open.empty()) break;  // of the function
                    Op& from = ops_.at(open.back());
                    from.end = ops_.size();
                    if (from.other == 0) from.other = from.end;
                    o.other = open.back() + 1;
                    open.pop_back();
                    break;
                }
                case wasm::Br: case wasm::BrIf: case wasm::Call: case wasm::LocalGet: case wasm::LocalSet: case wasm::LocalTee:
                    o.a = unsigned_number();
                    break;
                case wasm::BrTable:
                    for (Word n = unsigned_number() + 1; n > 0; --n) (void)unsigned_number();
                    break;
                case wasm::I32Const: case wasm::I64Const: o.a = signed_number(); break;
                case wasm::F32Const: for (int i = 0; i < 4; ++i) o.a |= static_cast<Word>(byte()) << (i * 8); break;
                case wasm::I32Load: case wasm::F32Load: case wasm::I32Load8S: case wasm::I32Load8U: case wasm::I32Load16S:
                case wasm::I32Load16U: case wasm::I32Store: case wasm::F32Store: case wasm::I32Store8: case wasm::I32Store16:
                    (void)unsigned_number();
                    o.b = unsigned_number();
                    break;
                case 0xFC:
                    if (unsigned_number() != 0) throw Refused("unknown 0xFC instruction");
                    break;
                default: break;
            }
            ops_.push_back(o);
        }
    }

    // ---- writing ----

    void put(Word w) { out_->push_back(w); }
    void constant(int d, Word v) { move_constant(*out_, d, v); }

    struct Label { bool cold = false; Word at = ~0u; };
    struct Jump { bool cold; Word at; int label; };
    int new_label() { labels_.push_back({}); return static_cast<int>(labels_.size()) - 1; }
    void bind(int label) { labels_[static_cast<std::size_t>(label)] = {out_ == &cold_, static_cast<Word>(out_->size())}; }
    void jump_with(Word instruction, int label) {
        jumps_.push_back({out_ == &cold_, static_cast<Word>(out_->size()), label});
        put(instruction);
    }
    void jump(int label) { jump_with(0x14000000, label); }
    void jump_out(Word instruction, Word target) {  // to a stub
        outside_.push_back({out_ == &cold_, static_cast<Word>(out_->size()), static_cast<int>(target)});
        put(instruction);
    }

    /// The unlikely code goes after the rest, then every distance is known.
    void resolve() {
        const Word start = static_cast<Word>(hot_.size());
        hot_.insert(hot_.end(), cold_.begin(), cold_.end());
        for (const Jump& j : jumps_) {
            const Label& l = labels_.at(static_cast<std::size_t>(j.label));
            if (l.at == ~0u) throw Refused("jump to nowhere");
            const Word from = j.at + (j.cold ? start : 0);
            const auto distance = static_cast<std::int32_t>(l.at + (l.cold ? start : 0) - from);
            Word& w = hot_[from];
            if ((w & 0x7C000000) == 0x14000000) {
                w |= static_cast<Word>(distance) & 0x03FFFFFF;
            } else {
                if (distance < -(1 << 18) || distance >= 1 << 18) throw Refused("jump too long");
                w |= (static_cast<Word>(distance) & 0x7FFFF) << 5;
            }
        }
        for (const Jump& j : outside_) {
            const Word from = j.at + (j.cold ? start : 0);
            hot_[from] |= (static_cast<Word>(j.label) - (position_ + from)) & 0x03FFFFFF;
        }
    }

    // ---- where values are ----

    /// The translator keeps nothing in locals from one block to the next, so each block has all the registers.
    void choose_homes(std::size_t from) {
        std::map<Word, int> uses;
        int depth = 0;
        for (std::size_t i = from; i < ops_.size(); ++i) {
            const Word c = ops_[i].code;
            if (c == wasm::LocalGet || c == wasm::LocalSet || c == wasm::LocalTee) ++uses[ops_[i].a];
            if (from == 0) continue;  // before the blocks: nothing but the budget
            if (c == wasm::If) ++depth;
            if (c == wasm::End && depth-- == 0) break;
        }
        for (Home& h : locals_) h.reg = -1;
        std::vector<std::pair<int, Word>> order;
        for (const auto& [local, n] : uses)
            if (local != 0 && local != kBudgetLocal) order.emplace_back(-n, local);
        std::sort(order.begin(), order.end());
        std::size_t next = 0;
        int next_float = 0;
        for (const auto& [n, local] : order) {
            Home& h = locals_.at(local);
            if (h.is_float) {
                if (next_float < kFloatHomes) h.reg = kFirstFloatHome + next_float++;
            } else if (next < kHomes.size()) {
                h.reg = kHomes[next++];
            }
        }
        locals_.at(kBudgetLocal).reg = kBudget;
    }

    Home& home(Word local) {
        if (local == 0) throw Refused("the parameter is used");
        return locals_.at(local);
    }

    void frame(Word op, int reg, Word slot) { put(op | (slot * 2) << 10 | r(kSp) << 5 | r(reg)); }  // 32 bits
    void load_slot(const Home& h, int reg) {
        if (h.wide) put(0xF9400000 | h.slot << 10 | r(kSp) << 5 | r(reg));
        else frame(h.is_float ? 0xBD400000 : 0xB9400000, reg, h.slot);
    }
    void store_slot(const Home& h, int reg) {
        if (h.wide) put(0xF9000000 | h.slot << 10 | r(kSp) << 5 | r(reg));
        else frame(h.is_float ? 0xBD000000 : 0xB9000000, reg, h.slot);
    }

    bool is_float(const Item& i) const {
        return i.is(Item::FloatConstant) || i.is(Item::FloatRegister) || i.is(Item::FloatSlot) || (i.is(Item::Local) && locals_[i.value].is_float);
    }

    /// Puts the item at this place of the stack in the frame, freeing its register.
    void spill(std::size_t place) {
        Item& i = stack_[place];
        const Word slot = static_cast<Word>(locals_.size() + place);
        if (slot >= kSlots) throw Refused("stack too deep");
        if (i.is(Item::Constant) || i.is(Item::FloatConstant)) return;
        if (i.is(Item::Flags)) {
            put(0x1A9F07E0 | (i.value ^ 1) << 12 | r(kScratch));
            frame(0xB9000000, kScratch, slot);
            i = {Item::Slot, slot};
        } else if (is_float(i)) {
            if (i.is(Item::FloatSlot)) return;
            frame(0xBD000000, use_float(i, kFloatScratch), slot);
            i = {Item::FloatSlot, slot};
        } else {
            if (i.is(Item::Slot)) return;
            if (i.is(Item::Local) && locals_[i.value].wide) throw Refused("64 bits on the stack");
            frame(0xB9000000, use(i, kScratch), slot);
            i = {Item::Slot, slot};
        }
    }

    bool in_use(Item::Kind kind, int reg) const {
        return std::any_of(stack_.begin(), stack_.end(), [&](const Item& i) { return i.is(kind) && i.value == r(reg); }) ||
               std::any_of(held_.begin(), held_.end(), [&](const Item& i) { return i.is(kind) && i.value == r(reg); });
    }
    int temporary(Item::Kind kind) {
        const int count = kind == Item::Register ? kTemporaries : kFloatTemporaries;
        for (int reg = 0; reg < count; ++reg)
            if (!in_use(kind, reg)) return reg;
        for (std::size_t i = 0; i < stack_.size(); ++i) {
            if (!stack_[i].is(kind) || r(count) <= stack_[i].value) continue;
            const int reg = static_cast<int>(stack_[i].value);
            spill(i);
            return reg;
        }
        throw Refused("no register left");
    }

    Item pop() {
        if (stack_.empty()) throw Refused("the stack is empty");
        const Item i = stack_.back();
        stack_.pop_back();
        return i;
    }
    void push(Item::Kind kind, int reg) { stack_.push_back({kind, r(reg)}); }

    /// The register with the value: `scratch` when it was not in one.
    int use(const Item& i, int scratch) {
        switch (i.kind) {
            case Item::Register: return static_cast<int>(i.value);
            case Item::Constant:
                if (i.value == 0) return kZero;
                if (i.value == kGuestRam) return kRamBase;
                if (i.value == ram_size_ - 4) return kRamLast;
                constant(scratch, i.value);
                return scratch;
            case Item::Local: {
                const Home& h = home(i.value);
                if (h.is_float) break;
                if (h.reg >= 0) return h.reg;
                load_slot(h, scratch);
                return scratch;
            }
            case Item::Slot: frame(0xB9400000, scratch, i.value); return scratch;
            default: break;
        }
        throw Refused("a whole number was expected");
    }
    int use_float(const Item& i, int scratch) {
        switch (i.kind) {
            case Item::FloatRegister: return static_cast<int>(i.value);
            case Item::FloatConstant:
                if (i.value == 0) {
                    put(two(0x1E270000, scratch, kZero));
                } else if (const auto field = float_immediate(i.value)) {
                    put(0x1E201000 | *field << 13 | r(scratch));
                } else {
                    constant(kScratch, i.value);
                    put(two(0x1E270000, scratch, kScratch));
                }
                return scratch;
            case Item::Local: {
                const Home& h = home(i.value);
                if (!h.is_float) break;
                if (h.reg >= 0) return h.reg;
                load_slot(h, scratch);
                return scratch;
            }
            case Item::FloatSlot: frame(0xBD400000, scratch, i.value); return scratch;
            default: break;
        }
        throw Refused("a floating point number was expected");
    }

    bool on_stack(Word local) const {
        return std::any_of(stack_.begin(), stack_.end(), [&](const Item& i) { return i.is(Item::Local) && i.value == local; });
    }
    /// Register for the result of an instruction: directly that of the local it is about to be put in, if possible.
    int target(Item::Kind kind) {
        if (at_ + 1 < ops_.size() && (ops_[at_ + 1].code == wasm::LocalSet || ops_[at_ + 1].code == wasm::LocalTee)) {
            const Word local = ops_[at_ + 1].a;
            if (local != 0 && !on_stack(local)) {
                const Home& h = home(local);
                if (h.reg >= 0 && h.is_float == (kind == Item::FloatRegister)) return h.reg;
            }
        }
        const bool last = at_ + 1 < ops_.size() && (ops_[at_ + 1].code == wasm::Else || ops_[at_ + 1].code == wasm::End);
        if (last && !controls_.empty() && controls_.back().result >= kTemporaries) {
            const Home& h = home(ops_[ops_[start_of_if()].end + 1].a);
            if (h.is_float == (kind == Item::FloatRegister)) return h.reg;
        }
        return temporary(kind);
    }
    std::size_t start_of_if() const { return controls_.back().start; }

    void set_local(Word local, const Item& v) {
        for (std::size_t i = 0; i < stack_.size(); ++i) {  // who still wants the old value
            if (!stack_[i].is(Item::Local) || stack_[i].value != local) continue;
            const bool number = locals_[local].is_float;
            held_ = {v};
            const int copy = temporary(number ? Item::FloatRegister : Item::Register);
            held_.clear();
            if (number) put(two(0x1E204000, copy, use_float(stack_[i], copy)));
            else put(three(0x2A000000, copy, kZero, use(stack_[i], copy)));
            stack_[i] = {number ? Item::FloatRegister : Item::Register, r(copy)};
        }
        const Home& h = home(local);
        if (h.is_float) {
            const int from = use_float(v, h.reg >= 0 ? h.reg : kFloatScratch);
            if (h.reg < 0) store_slot(h, from);
            else if (from != h.reg) put(two(0x1E204000, h.reg, from));
            return;
        }
        if (v.is(Item::Flags)) {
            const int to = h.reg >= 0 ? h.reg : kScratch;
            put(0x1A9F07E0 | (v.value ^ 1) << 12 | r(to));
            if (h.reg < 0) store_slot(h, to);
            return;
        }
        const int from = use(v, h.reg >= 0 ? h.reg : kScratch);
        if (h.reg < 0) store_slot(h, from);
        else if (from != h.reg) put(three(h.wide ? 0xAA000000 : 0x2A000000, h.reg, kZero, from));
    }

    // ---- control ----

    struct Control { Word code; int label; std::size_t height; int result = 0; std::size_t start = 0; };

    void begin_if() {
        const Op& o = ops_[at_];
        const std::size_t start = at_;
        const Item condition = pop();
        for (std::size_t i = 0; i < stack_.size(); ++i) spill(i);  // both ways must find things in the same place
        const bool has_else = o.other != o.end;
        const bool here = out_ == &hot_;  // what is already set aside goes in order
        const bool cold_else = here && has_else && contains(o.other, o.end, wasm::Call);
        const bool cold_body = here && !has_else && ops_[o.end - 1].code == wasm::Return;
        const int end = new_label();
        const int other = has_else ? new_label() : end;
        controls_.push_back({wasm::If, end, stack_.size(), o.a == wasm::None ? 0 : result_of_if(o), start});

        const int away = cold_body ? new_label() : other;
        branch(condition, cold_body, away);
        if (cold_body) {
            in_cold([&] {
                bind(away);
                steps(start + 1, o.end);
            });
            finish_if(o);
            return;
        }
        steps(start + 1, o.other);
        if (has_else) {
            put_result(o);
            if (cold_else) {
                in_cold([&] {
                    bind(other);
                    steps(o.other + 1, o.end);
                    put_result(o);
                    jump(end);
                });
            } else {
                jump(end);
                bind(other);
                steps(o.other + 1, o.end);
                put_result(o);
            }
        }
        finish_if(o);
    }
    /// Where the result of an `if` goes: the local that receives it, or w0 or s0. The rest of the stack is in the frame.
    int result_of_if(const Op& o) {
        if (o.end + 1 >= ops_.size() || ops_[o.end + 1].code != wasm::LocalSet) return 0;
        const Home& h = home(ops_[o.end + 1].a);
        return h.reg >= 0 && h.is_float == (o.a == wasm::F32) ? h.reg : 0;
    }
    void finish_if(const Op& o) {
        const int result = controls_.back().result;
        bind(controls_.back().label);
        stack_.resize(controls_.back().height);
        controls_.pop_back();
        if (o.a == wasm::I32) push(Item::Register, result);
        if (o.a == wasm::F32) push(Item::FloatRegister, result);
        at_ = o.end;
    }
    void put_result(const Op& o) {
        if (o.a == wasm::None) return;
        if (stack_.size() <= controls_.back().height) return;  // this way has already left
        materialize();
        const int to = controls_.back().result;
        const Item v = pop();
        if (o.a == wasm::F32) {
            const int from = use_float(v, to);
            if (from != to) put(two(0x1E204000, to, from));
        } else {
            const int from = use(v, to);
            if (from != to) put(three(0x2A000000, to, kZero, from));
        }
    }
    bool contains(std::size_t from, std::size_t to, Word code) const {
        for (std::size_t i = from; i < to; ++i)
            if (ops_[i].code == code) return true;
        return false;
    }
    template <typename F> void in_cold(F&& write) {
        auto* const before = out_;
        const auto saved = stack_;
        out_ = &cold_;
        write();
        out_ = before;
        stack_ = saved;
    }
    void steps(std::size_t from, std::size_t to) {
        for (at_ = from; at_ < to; ++at_) step();
    }
    /// Jumps when the condition is `wanted`.
    void branch(const Item& condition, bool wanted, int label) {
        if (condition.is(Item::Flags)) jump_with(0x54000000 | (wanted ? condition.value : condition.value ^ 1), label);
        else jump_with((wanted ? 0x35000000 : 0x34000000) | r(use(condition, kScratch)), label);
    }

    // ---- one instruction ----

    /// Flags last until the next comparison: whoever does not use them at once gets a number.
    void materialize() {
        if (stack_.empty() || !stack_.back().is(Item::Flags)) return;
        const Word condition = pop().value;
        const int d = temporary(Item::Register);
        put(0x1A9F07E0 | (condition ^ 1) << 12 | r(d));
        push(Item::Register, d);
    }

    void arithmetic(Word op, Word negated) {  // add, sub
        const Item b = pop();
        const Item a = pop();
        const int n = use(a, kScratch);
        const auto immediate = [&](Word instruction, Word v) {
            if (n == kZero) return false;  // there it would be the stack pointer
            if (v < 0x1000) put(instruction | v << 10 | r(n) << 5 | r(target(Item::Register)));
            else if ((v & 0xFFF) == 0 && v < 0x1000000) put(instruction | 1u << 22 | (v >> 12) << 10 | r(n) << 5 | r(target(Item::Register)));
            else return false;
            return true;
        };
        if (b.is(Item::Constant) && (immediate(op | 0x11000000, b.value) || immediate(negated | 0x11000000, 0 - b.value))) {
            push(Item::Register, static_cast<int>(out_->back() & 31));
            return;
        }
        const int m = use(b, kScratch2);
        const int d = result(Item::Register);
        put(three(op | 0x0B000000, d, n, m));
    }
    /// The operands are already in registers, so the result may take the place of one of them.
    int result(Item::Kind kind) {
        const int d = target(kind);
        push(kind, d);
        return d;
    }
    void bits(Word immediate, Word op) {
        const Item b = pop();
        const Item a = pop();
        const int n = use(a, kScratch);
        if (b.is(Item::Constant))
            if (const auto field = logical(b.value)) {
                put(immediate | *field | r(n) << 5 | r(result(Item::Register)));
                return;
            }
        const int m = use(b, kScratch2);
        put(three(op, result(Item::Register), n, m));
    }
    void shift(Word op) {
        const Item b = pop();
        const Item a = pop();
        const int n = use(a, kScratch);
        if (!b.is(Item::Constant)) {
            const int m = use(b, kScratch2);
            const Word instruction = op == wasm::I32Shl ? 0x1AC02000 : op == wasm::I32ShrU ? 0x1AC02400 : op == wasm::I32ShrS ? 0x1AC02800 : 0x1AC02C00;
            put(three(instruction, result(Item::Register), n, m));
            return;
        }
        const Word s = b.value & 31;
        const int d = result(Item::Register);
        if (op == wasm::I32Shl) put(two(0x53000000 | ((32 - s) & 31) << 16 | (31 - s) << 10, d, n));
        else if (op == wasm::I32ShrU) put(two(0x53007C00 | s << 16, d, n));
        else if (op == wasm::I32ShrS) put(two(0x13007C00 | s << 16, d, n));
        else put(three(0x13800000 | s << 10, d, n, n));
    }
    void compare(Cond condition) {
        const Item b = pop();
        const Item a = pop();
        const int n = use(a, kScratch);
        if (b.is(Item::Constant) && b.value < 0x1000 && n != kZero) put(0x7100001F | b.value << 10 | r(n) << 5);
        else if (b.is(Item::Constant) && 0 - b.value < 0x1000 && n != kZero) put(0x3100001F | (0 - b.value) << 10 | r(n) << 5);
        else put(three(0x6B00001F, 0, n, use(b, kScratch2)));
        stack_.push_back({Item::Flags, condition});
    }
    void compare_floats(Cond condition) {
        const Item b = pop();
        const Item a = pop();
        const int n = use_float(a, kFloatScratch);
        put(three(0x1E202000, 0, n, use_float(b, kFloatScratch2)));
        stack_.push_back({Item::Flags, condition});
    }
    void one(Word op) {
        const int n = use(pop(), kScratch);
        put(two(op, result(Item::Register), n));
    }
    void float_one(Word op) {
        const int n = use_float(pop(), kFloatScratch);
        put(two(op, result(Item::FloatRegister), n));
    }
    void float_two(Word op) {
        const Item b = pop();
        const Item a = pop();
        const int n = use_float(a, kFloatScratch);
        const int m = use_float(b, kFloatScratch2);
        put(three(op, result(Item::FloatRegister), n, m));
    }
    void remainder(bool is_signed) {
        const Item b = pop();
        const Item a = pop();
        const int n = use(a, kScratch);
        const int m = use(b, kScratch2);
        held_ = {a, b};
        const int quotient = temporary(Item::Register);  // not a local's: both operands are read again
        held_.clear();
        put(three(is_signed ? 0x1AC00C00 : 0x1AC00800, quotient, n, m));
        put(three(0x1B008000 | r(n) << 10, quotient, quotient, m));
        push(Item::Register, quotient);
    }

    /// Writes a load or a store: `op` is the form with an unsigned offset, counted in units of `size`.
    void access(Word op, int reg, const Item& address, Word offset, Word size) {
        if (address.is(Item::Constant)) {
            const Word at = address.value + offset - kContextWindow;
            if (at / size >= 0x1000 || at % size != 0) throw Refused("outside the context");
            put(op | (at / size) << 10 | r(kContext) << 5 | r(reg));
            return;
        }
        if (offset < kRamWindow) throw Refused("unknown memory");
        const int index = use(address, kScratch);
        const Word delta = offset - kRamWindow;
        if (delta == 0) {
            put(three((op & ~0x01000000u) | 0x00204800, reg, kRam, index));
            return;
        }
        if (delta % size != 0) throw Refused("odd offset");
        put(three(0x8B204000, kScratch, kRam, index));
        put(op | (delta / size) << 10 | r(kScratch) << 5 | r(reg));
    }
    void load(Word op, Word size, bool number = false) {
        const Item address = pop();
        const Item::Kind kind = number ? Item::FloatRegister : Item::Register;
        const int d = target(kind);
        access(op, d, address, ops_[at_].b, size);
        push(kind, d);
    }
    void store(Word op, Word size, bool number = false) {
        const Item value = pop();
        const Item address = pop();
        const int from = number ? use_float(value, kFloatScratch) : use(value, kScratch2);  // may use kScratch
        access(op, from, address, ops_[at_].b, size);
    }

    void call(Word which) {
        const std::size_t count = which == 0 ? 2 : 3;
        if (which > 1 || stack_.size() < count) throw Refused("unknown call");
        for (std::size_t i = 0; i < stack_.size(); ++i)
            if (!stack_[i].is(Item::Local) || i < stack_.size() - count) spill(i);
        for (std::size_t i = count; i-- > 0;) {
            const Item argument = pop();
            const int to = static_cast<int>(i);
            const int from = use(argument, to);
            if (from != to) put(three(0x2A000000, to, kZero, from));
        }
        jump_out(0x94000000, stubs_.call[which]);
        push(Item::Register, 0);
    }

    void step() {
        const Op& o = ops_[at_];
        switch (o.code) {
            case wasm::If: case wasm::BrIf: case wasm::Select: case wasm::I32Eqz: case wasm::LocalSet: case wasm::LocalTee: case wasm::Drop: break;
            default: materialize();
        }
        switch (o.code) {
            // Control
            case wasm::Loop: controls_.push_back({o.code, -1, 0}); return;
            case wasm::Block: {
                // The first block to be opened is the last to be closed.
                std::size_t opened = 0;
                for (const Control& c : controls_) opened += c.code == wasm::Block ? 1 : 0;
                if (opened >= blocks_) throw Refused("too many blocks");
                controls_.push_back({o.code, block_labels_[blocks_ - 1 - opened], 0});
                return;
            }
            case wasm::BrTable: stack_.clear(); return;  // entering goes straight to the block, see run()
            case wasm::If: begin_if(); return;
            case wasm::End:
                if (controls_.empty()) return;
                stack_.clear();
                if (controls_.back().code == wasm::Block) {
                    bind(controls_.back().label);
                    choose_homes(at_ + 1);
                }
                controls_.pop_back();
                return;
            case wasm::Unreachable: put(0xD4200000); return;  // brk
            case wasm::Return: {
                const int from = use(pop(), 0);
                if (from != 0) put(three(0x2A000000, 0, kZero, from));
                jump_out(0x14000000, stubs_.leave);
                return;
            }
            case wasm::Br: case wasm::BrIf: {
                if (o.a >= controls_.size()) throw Refused("jump out of the function");
                const Control& to = controls_[controls_.size() - 1 - o.a];
                if (to.code == wasm::Block) {
                    if (o.code == wasm::Br) jump(to.label);
                    else branch(pop(), true, to.label);
                } else {
                    if (to.code != wasm::Loop || o.code != wasm::Br || next_block_ >= blocks_) throw Refused("unknown jump");
                    jump(block_labels_[next_block_]);
                    next_block_ = ~std::size_t{0};
                }
                return;
            }
            case wasm::Call: call(o.a); return;
            // Values
            case wasm::Drop: (void)pop(); return;
            case wasm::I32Const: case wasm::I64Const: stack_.push_back({Item::Constant, o.a}); return;
            case wasm::F32Const: stack_.push_back({Item::FloatConstant, o.a}); return;
            case wasm::LocalGet: stack_.push_back({Item::Local, o.a}); return;
            case wasm::LocalSet: case wasm::LocalTee: {
                const Item v = pop();
                if (o.a == 0) {  // the block to continue from
                    if (!v.is(Item::Constant) || o.code != wasm::LocalSet) throw Refused("unknown jump");
                    next_block_ = v.value;
                    return;
                }
                if (o.a == kBudgetLocal && controls_.empty()) {
                    budget_ = v.value;
                    return;
                }
                set_local(o.a, v);
                if (o.code == wasm::LocalTee) stack_.push_back({Item::Local, o.a});
                return;
            }
            case wasm::Select: {
                const Item condition = pop();
                const Item b = pop();
                const Item a = pop();
                Word c = condition.value;
                if (!condition.is(Item::Flags)) {
                    c = NE;
                    const int n = use(condition, kScratch);
                    put(n == kZero ? 0x6B1F03FF : 0x7100001F | r(n) << 5);
                }
                if (is_float(a)) {
                    const int n = use_float(a, kFloatScratch);
                    const int m = use_float(b, kFloatScratch2);
                    put(three(0x1E200C00 | c << 12, result(Item::FloatRegister), n, m));
                } else {
                    const int n = use(a, kScratch);
                    const int m = use(b, kScratch2);
                    put(three(0x1A800000 | c << 12, result(Item::Register), n, m));
                }
                return;
            }
            // Memory
            case wasm::I32Load: load(0xB9400000, 4); return;
            case wasm::I32Load8S: load(0x39C00000, 1); return;
            case wasm::I32Load8U: load(0x39400000, 1); return;
            case wasm::I32Load16S: load(0x79C00000, 2); return;
            case wasm::I32Load16U: load(0x79400000, 2); return;
            case wasm::F32Load: load(0xBD400000, 4, true); return;
            case wasm::I32Store: store(0xB9000000, 4); return;
            case wasm::I32Store8: store(0x39000000, 1); return;
            case wasm::I32Store16: store(0x79000000, 2); return;
            case wasm::F32Store: store(0xBD000000, 4, true); return;
            // Whole numbers
            case wasm::I32Eqz: {
                const Item v = pop();
                if (v.is(Item::Flags)) {
                    stack_.push_back({Item::Flags, v.value ^ 1});
                    return;
                }
                const int n = use(v, kScratch);
                put(n == kZero ? 0x6B1F03FF : 0x7100001F | r(n) << 5);
                stack_.push_back({Item::Flags, EQ});
                return;
            }
            case wasm::I32Eq: compare(EQ); return;
            case wasm::I32Ne: compare(NE); return;
            case wasm::I32LtS: compare(LT); return;
            case wasm::I32LtU: compare(LO); return;
            case wasm::I32GtS: compare(GT); return;
            case wasm::I32GtU: compare(HI); return;
            case wasm::I32LeS: compare(LE); return;
            case wasm::I32LeU: compare(LS); return;
            case wasm::I32GeS: compare(GE); return;
            case wasm::I32Add: arithmetic(0, 0x40000000); return;
            case wasm::I32Sub: arithmetic(0x40000000, 0); return;
            case wasm::I32And: bits(0x12000000, 0x0A000000); return;
            case wasm::I32Or: bits(0x32000000, 0x2A000000); return;
            case wasm::I32Xor: bits(0x52000000, 0x4A000000); return;
            case wasm::I32Shl: case wasm::I32ShrU: case wasm::I32ShrS: case wasm::I32Rotr: shift(o.code); return;
            case wasm::I32Clz: one(0x5AC01000); return;
            case wasm::I32Extend8S: one(0x13001C00); return;
            case wasm::I32Extend16S: one(0x13003C00); return;
            case wasm::I32DivS: case wasm::I32DivU: {
                const Item b = pop();
                const Item a = pop();
                const int n = use(a, kScratch);
                const int m = use(b, kScratch2);
                put(three(o.code == wasm::I32DivS ? 0x1AC00C00 : 0x1AC00800, result(Item::Register), n, m));
                return;
            }
            case wasm::I32RemS: remainder(true); return;
            case wasm::I32RemU: remainder(false); return;
            case wasm::I64ExtendI32S: one(0x93407C00); return;
            case wasm::I64ExtendI32U: {
                const int n = use(pop(), kScratch);
                put(three(0x2A000000, result(Item::Register), kZero, n));
                return;
            }
            case wasm::I64Mul: {
                const Item b = pop();
                const Item a = pop();
                const int n = use(a, kScratch);
                const int m = use(b, kScratch2);
                put(three(0x9B007C00, result(Item::Register), n, m));
                return;
            }
            case wasm::I64ShrU: {
                const Item by = pop();
                if (!by.is(Item::Constant) || by.value != 32) throw Refused("unknown 64 bit shift");
                one(0xD360FC00);
                return;
            }
            case wasm::I32WrapI64: {
                const int n = use(pop(), kScratch);
                put(three(0x2A000000, result(Item::Register), kZero, n));
                return;
            }
            // Floating point
            case wasm::F32Add: float_two(0x1E202800); return;
            case wasm::F32Sub: float_two(0x1E203800); return;
            case wasm::F32Mul: float_two(0x1E200800); return;
            case wasm::F32Div: float_two(0x1E201800); return;
            case wasm::F32Abs: float_one(0x1E20C000); return;
            case wasm::F32Neg: float_one(0x1E214000); return;
            case wasm::F32Sqrt: float_one(0x1E21C000); return;
            case wasm::F32Nearest: float_one(0x1E244000); return;
            case wasm::F32Ceil: float_one(0x1E24C000); return;
            case wasm::F32Floor: float_one(0x1E254000); return;
            // With a not-a-number these are all false, "not equal" apart.
            case wasm::F32Eq: compare_floats(EQ); return;
            case wasm::F32Ne: compare_floats(NE); return;
            case wasm::F32Lt: compare_floats(MI); return;
            case wasm::F32Le: compare_floats(LS); return;
            case wasm::F32Gt: compare_floats(GT); return;
            case wasm::F32Ge: compare_floats(GE); return;
            case wasm::F32ConvertI32S: {
                const int n = use(pop(), kScratch);
                put(two(0x1E220000, result(Item::FloatRegister), n));
                return;
            }
            case wasm::F32ReinterpretI32: {
                const int n = use(pop(), kScratch);
                put(two(0x1E270000, result(Item::FloatRegister), n));
                return;
            }
            case wasm::I32ReinterpretF32: {
                const int n = use_float(pop(), kFloatScratch);
                put(two(0x1E260000, result(Item::Register), n));
                return;
            }
            case 0xFC: {  // as in WebAssembly: 0 for not-a-number, else the nearest that fits
                const int n = use_float(pop(), kFloatScratch);
                put(two(0x1E380000, result(Item::Register), n));
                return;
            }
            default: throw Refused("unknown instruction");
        }
    }

    static constexpr Word kBudgetLocal = 1;  // the first that the translator asks for

    const std::vector<std::uint8_t>& bytes_;
    std::size_t blocks_;
    Word ram_size_;
    const Stubs& stubs_;
    Word position_;
    std::size_t read_ = 0;
    std::vector<Home> locals_;
    std::vector<Op> ops_;
    std::size_t at_ = 0;
    std::vector<Word> hot_;
    std::vector<Word> cold_;
    std::vector<Word>* out_ = &hot_;
    std::vector<Label> labels_;
    std::vector<Jump> jumps_;
    std::vector<Jump> outside_;
    std::vector<int> block_labels_;
    std::vector<Control> controls_;
    std::vector<Item> stack_;
    std::vector<Item> held_;  // taken from the stack, still needed
    std::size_t next_block_ = ~std::size_t{0};
    Word budget_ = 0;
};

}  // namespace

Stubs make_stubs(std::uint32_t code_start, std::uint32_t code_words, std::uint32_t ram_size, const std::array<std::uint64_t, 2>& functions) {
    Stubs s;
    auto& c = s.code;
    const auto pair = [&](Word op, int a, int b, Word at) { c.push_back(op | (at / 8) << 15 | r(b) << 10 | r(kSp) << 5 | r(a)); };
    const auto saved = [&](bool load) {
        const Word whole = load ? 0xA9400000 : 0xA9000000;
        const Word number = load ? 0x6D400000 : 0x6D000000;
        pair(whole, 29, 30, 0);
        for (int i = 0; i < 5; ++i) pair(whole, 19 + i * 2, 20 + i * 2, 16 + r(i) * 16);
        for (int i = 0; i < 4; ++i) pair(number, 8 + i * 2, 9 + i * 2, 96 + r(i) * 16);
    };
    constexpr Word kSaved = 160;

    s.enter = static_cast<Word>(c.size());
    c.push_back(0xD10003FF | kSaved << 10);           // sub sp, sp, #160
    saved(false);
    c.push_back(0xD1400000 | (kFrame >> 12) << 10 | r(kSp) << 5 | r(kSp));
    c.push_back(three(0xAA000000, kLinks, kZero, 1));
    const auto from_links = [&](Word op, int reg, std::size_t offset, Word size) {
        c.push_back(op | (static_cast<Word>(offset) / size) << 10 | r(kLinks) << 5 | r(reg));
    };
    from_links(0xF9400000, kContext, offsetof(Links, context), 8);
    from_links(0xF9400000, kRam, offsetof(Links, ram), 8);
    from_links(0xF9400000, kEntries, offsetof(Links, entries), 8);
    from_links(0xB9400000, kDispatches, offsetof(Links, dispatches), 4);
    move_constant(c, kRamBase, kGuestRam);
    move_constant(c, kRamLast, ram_size - 4);
    c.push_back(two(0xD61F0000, 0, 0));               // br x0

    // Goes on in the next region without coming back to C++, when there is one.
    s.leave = static_cast<Word>(c.size());
    std::vector<std::size_t> out;
    const auto away = [&](Word op) { out.push_back(c.size()); c.push_back(op); };
    c.push_back(0x71000400 | r(kDispatches) << 5 | r(kDispatches));  // subs w25, w25, #1
    away(0x54000000 | EQ);
    c.push_back(0x7200041F);                          // tst w0, #3
    away(0x54000000 | NE);
    move_constant(c, 2, code_start);
    c.push_back(three(0x4B000000, 1, 0, 2));
    c.push_back(two(0x53027C00, 1, 1));               // lsr w1, w1, #2
    move_constant(c, 2, code_words);
    c.push_back(three(0x6B00001F, 0, 1, 2));
    away(0x54000000 | HS);
    c.push_back(three(0x8B000000 | 4 << 10, 1, kEntries, 1));  // add x1, x26, x1, lsl #4
    c.push_back(two(0xF9400000, 2, 1));
    away(0xB4000000 | 2);                             // cbz x2
    c.push_back(two(0xD61F0000, 0, 2));               // br x2
    for (const std::size_t at : out) c[at] |= static_cast<Word>(c.size() - at) << 5;
    c.push_back(0xB9000000 | (static_cast<Word>(offsetof(Links, dispatches)) / 4) << 10 | r(kLinks) << 5 | r(kDispatches));
    c.push_back(0x91400000 | (kFrame >> 12) << 10 | r(kSp) << 5 | r(kSp));
    saved(true);
    c.push_back(0x910003FF | kSaved << 10);
    c.push_back(0xD65F03C0);

    // C functions may change x0-x17 and v16-v31, where the regions keep their locals.
    for (std::size_t which = 0; which < 2; ++which) {
        s.call[which] = static_cast<Word>(c.size());
        constexpr Word kKept = 16 + 64 + 128;
        const auto kept = [&](bool load) {
            pair(load ? 0xA9400000 : 0xA9000000, 29, 30, 0);
            for (int i = 0; i < 4; ++i) pair(load ? 0xA9400000 : 0xA9000000, 8 + i * 2, 9 + i * 2, 16 + r(i) * 16);
            for (int i = 0; i < 8; ++i) pair(load ? 0x6D400000 : 0x6D000000, 16 + i * 2, 17 + i * 2, 80 + r(i) * 16);
        };
        c.push_back(0xD10003FF | kKept << 10);
        kept(false);
        if (functions[which] != 0)
            for (Word part = 0; part < 4; ++part)
                c.push_back((part == 0 ? 0xD2800000 : 0xF2800000) | part << 21 | static_cast<Word>((functions[which] >> (part * 16)) & 0xFFFF) << 5 | r(kScratch));
        s.place[which] = static_cast<Word>(c.size());
        c.push_back(functions[which] != 0 ? two(0xD63F0000, 0, kScratch) : 0xD503201F);
        kept(true);
        c.push_back(0x910003FF | kKept << 10);
        c.push_back(0xD65F03C0);
    }
    return s;
}

Compiled compile(const std::vector<std::uint8_t>& function, std::size_t blocks, std::uint32_t ram_size, const Stubs& stubs, std::uint32_t position) {
    try {
        return Compiler(function, blocks, ram_size, stubs, position).run();
    } catch (const Refused&) {
        return {};
    }
}

}  // namespace regionjit::arm64
