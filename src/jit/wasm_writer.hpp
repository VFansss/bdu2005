// SPDX-License-Identifier: MIT
// The few pieces of the WebAssembly binary format that region_jit needs.
#pragma once

#include <bit>
#include <cstdint>
#include <string_view>
#include <vector>

namespace regionjit {

namespace wasm {
enum Op : std::uint8_t {
    Unreachable = 0x00, Block = 0x02, Loop = 0x03, If = 0x04, Else = 0x05, End = 0x0B, Br = 0x0C, BrIf = 0x0D, BrTable = 0x0E,
    Return = 0x0F, Call = 0x10, Drop = 0x1A, Select = 0x1B, LocalGet = 0x20, LocalSet = 0x21, LocalTee = 0x22,
    I32Load = 0x28, F32Load = 0x2A, I32Load8S = 0x2C, I32Load8U = 0x2D, I32Load16S = 0x2E, I32Load16U = 0x2F,
    I32Store = 0x36, F32Store = 0x38, I32Store8 = 0x3A, I32Store16 = 0x3B, I32Const = 0x41, I64Const = 0x42, F32Const = 0x43, F64Const = 0x44,
    I32Eqz = 0x45, I32Eq = 0x46, I32Ne = 0x47, I32LtS = 0x48, I32LtU = 0x49, I32GtS = 0x4A, I32GtU = 0x4B, I32LeS = 0x4C, I32LeU = 0x4D,
    I32GeS = 0x4E, F32Eq = 0x5B, F32Ne = 0x5C, F32Lt = 0x5D, F32Gt = 0x5E, F32Le = 0x5F, F32Ge = 0x60,
    I32Clz = 0x67, I32Add = 0x6A, I32Sub = 0x6B, I32DivS = 0x6D, I32DivU = 0x6E, I32RemS = 0x6F, I32RemU = 0x70, I32And = 0x71,
    I32Or = 0x72, I32Xor = 0x73, I32Shl = 0x74, I32ShrS = 0x75, I32ShrU = 0x76, I32Rotl = 0x77, I32Rotr = 0x78, I64Mul = 0x7E, I64ShrU = 0x88,
    F32Abs = 0x8B, F32Neg = 0x8C, F32Ceil = 0x8D, F32Floor = 0x8E, F32Nearest = 0x90, F32Sqrt = 0x91, F32Add = 0x92, F32Sub = 0x93,
    F32Mul = 0x94, F32Div = 0x95, F64Floor = 0x9C, F64Add = 0xA0, I32WrapI64 = 0xA7, I64ExtendI32S = 0xAC, I64ExtendI32U = 0xAD,
    F32ConvertI32S = 0xB2, F64PromoteF32 = 0xBB, I32ReinterpretF32 = 0xBC, F32ReinterpretI32 = 0xBE, I32Extend8S = 0xC0, I32Extend16S = 0xC1,
};
enum Type : std::uint8_t { I32 = 0x7F, I64 = 0x7E, F32 = 0x7D, F64 = 0x7C, None = 0x40 };
}  // namespace wasm

class Bytes {
public:
    std::vector<std::uint8_t> data;

    void u8(std::uint8_t v) { data.push_back(v); }
    void u32(std::uint32_t v) {  // LEB128
        for (; v >= 0x80; v >>= 7) u8(static_cast<std::uint8_t>(v | 0x80));
        u8(static_cast<std::uint8_t>(v));
    }
    void s32(std::int32_t v) {
        while (v < -64 || v > 63) {
            u8(static_cast<std::uint8_t>((v & 0x7F) | 0x80));
            v >>= 7;
        }
        u8(static_cast<std::uint8_t>(v & 0x7F));
    }
    void bits(std::uint32_t v) { for (int i = 0; i < 4; ++i) u8(static_cast<std::uint8_t>(v >> (i * 8))); }
    void name(std::string_view text) { u32(static_cast<std::uint32_t>(text.size())); data.insert(data.end(), text.begin(), text.end()); }
    void append(const Bytes& other) { data.insert(data.end(), other.data.begin(), other.data.end()); }
    void sized(const Bytes& other) { u32(static_cast<std::uint32_t>(other.data.size())); append(other); }
    void section(std::uint8_t id, const Bytes& content) { u8(id); sized(content); }

    // Instructions
    void op(wasm::Op o) { u8(o); }
    template <typename... More>
    void op(wasm::Op o, More... more) { u8(o); op(more...); }
    void i32(std::uint32_t v) { u8(wasm::I32Const); s32(static_cast<std::int32_t>(v)); }
    void f32(float v) { u8(wasm::F32Const); bits(std::bit_cast<std::uint32_t>(v)); }
    void get(std::uint32_t local) { u8(wasm::LocalGet); u32(local); }
    void set(std::uint32_t local) { u8(wasm::LocalSet); u32(local); }
    void tee(std::uint32_t local) { u8(wasm::LocalTee); u32(local); }
    void br(std::uint32_t depth) { u8(wasm::Br); u32(depth); }
    void br_if(std::uint32_t depth) { u8(wasm::BrIf); u32(depth); }
    void begin(wasm::Op block, wasm::Type result = wasm::None) { u8(block); u8(result); }
    void memory(wasm::Op access, std::uint32_t align, std::uint32_t offset) { u8(access); u32(align); u32(offset); }
};

}  // namespace regionjit
