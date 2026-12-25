// The answers Smart Bomb gets from src/game/, on an empty machine: no game data.
#include "board_touch.hpp"
#include "bomb_seed.hpp"
#include "cheats.hpp"
#include "debug_mode.hpp"
#include "direct_touch.hpp"
#include "frame_rate.hpp"
#include "menu_touch.hpp"
#include "options_menu.hpp"
#include "piece_choice.hpp"
#include "player_name.hpp"
#include "quick_loading.hpp"
#include "smart_bomb.hpp"

#include "kernel.hpp"

#include "psprecomp/interpreter.hpp"
#include "psprecomp/runtime.hpp"

#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace {

constexpr std::uint32_t kReturn = 0x08804000;
constexpr std::uint32_t kIn = 0x08900000;
constexpr std::uint32_t kOut = 0x08900100;

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        ++failures;
        std::cerr << "[FAIL] " << what << '\n';
    }
}

std::uint32_t call(psprecomp::Runtime& rt, const char* library, std::uint32_t nid,
                   std::initializer_list<std::uint32_t> args) {
    auto& ctx = rt.cpu();
    ctx.set_gpr(31, kReturn);
    unsigned reg = 4;
    for (const std::uint32_t value : args) ctx.set_gpr(reg++, value);
    ctx.pc = 0;
    rt.invoke_import(library, nid, ctx);
    check(ctx.pc == kReturn, "the call returns to its caller");
    return ctx.gpr[2];
}

/// The game's side of the system keyboard: opens it with `given` and room for `size` characters with the final zero.
struct SystemKeyboard {
    static constexpr std::uint32_t kParams = 0x08900200, kData = 0x08900300, kGiven = 0x08900400, kText = 0x08900500;
    psprecomp::Runtime& rt;

    SystemKeyboard(psprecomp::Runtime& runtime, const std::string& given, std::uint32_t size, std::uint32_t limit) : rt(runtime) {
        auto& memory = rt.memory();
        memory.store32(kParams + 0x34, kData);
        memory.store32(kData + 0x20, kGiven);
        memory.store32(kData + 0x24, size);
        memory.store32(kData + 0x28, kText);
        memory.store32(kData + 0x2C, 0);
        memory.store32(kData + 0x30, limit);
        for (std::uint32_t i = 0; i <= given.size(); ++i)
            memory.store16(kGiven + i * 2, i < given.size() ? static_cast<std::uint16_t>(given[i]) : 0);
        memory.store16(kText, 0xEEEE);
        call(rt, "sceUtility", 0xF6269B82, {kParams});
    }
    std::uint32_t status() { return call(rt, "sceUtility", 0xF3F76017, {}); }
    std::uint32_t result() { return rt.memory().load32(kData + 0x2C); }
    std::string text() {
        std::string text;
        for (std::uint32_t at = kText; rt.memory().load16(at) != 0; at += 2) text += static_cast<char>(rt.memory().load16(at));
        return text;
    }
    /// Answers, and returns what the game reads.
    std::string answer(const std::optional<std::string>& name) {
        status();
        status();
        bomb2k5::answer_name(name);
        status();
        check(status() == 3, "the keyboard has finished");
        call(rt, "sceUtility", 0x3DFAEBA9, {});
        check(status() == 4 && status() == 0, "and closes");
        return result() == 2 ? text() : "result " + std::to_string(result());
    }
};

void test_quick_loading(psprecomp::Runtime& rt) {
    auto& memory = rt.memory();
    constexpr std::uint32_t kStep = 0x08874DBC, kFirst = 0x08868888, kSecond = 0x089414C0, kOriginalCall = 0x0E21D36F;
    const auto write = [&](std::uint32_t address, std::initializer_list<std::uint32_t> words) {
        for (const std::uint32_t word : words) memory.store32(address, word), address += 4;
    };
    write(kStep, {0x27BDFFB0, 0xAFB10038, 0x8C910120, 0x34050002});
    memory.store32(kFirst, kOriginalCall);
    check(!bomb2k5::install_quick_loading(memory) && memory.load32(kFirst) == kOriginalCall, "loading: unknown code is left alone");
    memory.store32(kSecond, kOriginalCall);
    check(bomb2k5::install_quick_loading(memory), "loading: known code is accepted");
    check(memory.load32(kFirst) == 0x0E200140 && memory.load32(kSecond) == 0x0E200140, "both calls take all the steps");  // jal 0x08800500

    // In place of the game's function, one that takes the next state from a table and counts its calls.
    constexpr std::uint32_t kBank = 0x08910000, kTable = kBank + 0x200, kCount = kBank + 0x124;
    write(kStep, {0x8C880120, 0x00084080, 0x01044021, 0x8D020200, 0x8C890124, 0x25290001, 0xAC890124, 0x34040000, 0x03E00008, 0x00000000});
    //            lw t0,120(a0) sll t0,2    addu t0,a0  lw v0,200(t0) lw t1,124(a0) addiu t1,1 sw t1,124(a0) a0 = 0  jr ra       nop
    const auto load = [&](std::uint32_t state, std::initializer_list<std::uint32_t> table) {
        write(kTable, table);
        memory.store32(kCount, 0);
        memory.store32(kBank + 0x120, state);
        auto& ctx = rt.cpu();
        ctx.set_gpr(4, kBank);
        ctx.set_gpr(29, 0x09F00000);
        ctx.set_gpr(31, kReturn);
        ctx.pc = bomb2k5::kLoadingMemory;
        for (int blocks = 0; blocks < 200 && ctx.pc != kReturn; ++blocks) {
            (void)psprecomp::interpret_one_block(rt, ctx);
            if (ctx.pc == bomb2k5::kLoadingMemory + 0x1C) memory.store32(kBank + 0x120, ctx.gpr[2]);  // the state moves on
        }
        check(ctx.pc == kReturn && ctx.gpr[29] == 0x09F00000, "loading: it returns");
        return std::pair(ctx.gpr[2], memory.load32(kCount));
    };
    check(load(0, {0}) == std::pair(0u, 1u), "loading: nothing to do");
    check(load(2, {0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 0}) == std::pair(0u, 9u), "loading: all the steps at once");
    check(load(2, {0, 1, 3, 4, 5, 5}) == std::pair(5u, 4u), "loading: a step that waits ends it");
    check(load(2, {0, 1, 0x15}) == std::pair(0x15u, 1u), "loading: so does a failure");
}

void test_piece_choice(psprecomp::Runtime& rt) {
    auto& memory = rt.memory();
    constexpr std::uint32_t kFind = 0x0881F5A0, kPiece = 0x08C00000, kNode = 0x08C02000, kAnswer = 0x08C04000;
    check(!bomb2k5::install_piece_choice(memory), "choice: unknown code is left alone");
    std::uint32_t at = kFind;
    for (const std::uint32_t word : {0x27BDFC80u, 0xE7B4034Cu, 0xE7B60350u, 0xE7B80354u}) memory.store32(at, word), at += 4;
    check(bomb2k5::install_piece_choice(memory), "choice: known code is accepted");
    memory.store32(kFind + 8, 0x03E00008);  // in place of the rest of the function: jr ra, sp back
    memory.store32(kFind + 12, 0x27BD0380);
    memory.store32(kPiece + 0x14D0, kNode);
    memory.store32(kNode + 0x104, 0x1234);
    const auto ask = [&] {
        memory.store32(kAnswer, 0);
        auto& ctx = rt.cpu();
        ctx.set_gpr(4, kAnswer);
        ctx.set_gpr(29, 0x09F00000);
        ctx.set_gpr(31, kReturn);
        ctx.pc = kFind;
        for (int blocks = 0; blocks < 20 && ctx.pc != kReturn; ++blocks) (void)psprecomp::interpret_one_block(rt, ctx);
        check(ctx.pc == kReturn && ctx.gpr[29] == 0x09F00000 && ctx.gpr[2] == kAnswer, "choice: it returns");
        return memory.load32(kAnswer);
    };
    check(ask() == 0, "choice: without one the game's function answers");
    bomb2k5::choose_piece(memory, kPiece);
    check(ask() == 0x1234 && ask() == 0, "choice: the name of the piece, once");
    bomb2k5::choose_piece(memory, kPiece);
    bomb2k5::choose_piece(memory, 0);
    check(ask() == 0, "choice: it can be taken back");
}

/// The puzzles of BoardTouch, on small boards seen straight from above: 32.8 pixels for a unit, z down.
void test_board_touch(psprecomp::Runtime& rt) {
    auto& memory = rt.memory();
    constexpr std::uint32_t kPuzzle = 0x08C20000, kData = kPuzzle + 0x1230, kPieces = 0x08C30000, kNodes = 0x08C50000;
    const auto put = [&](std::uint32_t address, float value) { memory.store32(address, std::bit_cast<std::uint32_t>(value)); };
    const auto open = [&](std::size_t kind) {
        for (std::uint32_t at = kPuzzle; at < kPuzzle + 0x3000; at += 4) memory.store32(at, 0);
        memory.store32(kPuzzle, 0x08986C30 + static_cast<std::uint32_t>(kind) * 0x158);
        const std::uint32_t camera = kind == 1 ? kData : kPuzzle + 0x580;  // Balls has one of its own
        put(camera + 4, 10.005F);
        put(camera + 20, 0.70711F);  // it looks down, with the top of the picture towards -z
        put(camera + 24, -0.70711F);
    };
    const auto piece = [&](std::uint32_t number, float x, float z) {
        const std::uint32_t at = kPieces + number * 0x2000;
        put(at + 0x30, x);
        put(at + 0x38, z);
        memory.store32(at + 0x14D0, kNodes + number * 0x1000);
        memory.store32(kNodes + number * 0x1000 + 0x104, 100 + number);
        memory.store8(kNodes + number * 0x1000 + 0x4AD, 1);
        return at;
    };
    bomb2k5::BoardTouch boards;
    bool before = false;
    const auto frame = [&](bool finger, float x = 0, float z = 0) {
        bomb2k5::Pad pad;
        pad.finger = finger, pad.finger_x = 240 + x * 32.8F, pad.finger_y = 136 + z * 32.8F;
        boards.apply(memory, pad, kPuzzle, finger && !before);
        before = finger;
        return pad;
    };
    using Buttons = std::vector<std::uint32_t>;
    // The buttons a tap presses, one after the other. `answer` is what the game does with each.
    const auto tap = [&](float x, float z, const auto& answer) {
        Buttons buttons;
        std::uint32_t last = 0;
        for (int i = 0; i < 150; ++i) {
            const std::uint32_t now = frame(i < 4, x, z).buttons;
            if (now != 0 && last == 0) {
                buttons.push_back(now);
                answer(now);
            }
            last = now;
        }
        return buttons;
    };
    const auto nothing = [](std::uint32_t) {};
    const auto chosen = [&] { return memory.load32(0x088005BC) - 100; };

    open(7);
    memory.store32(kData + 0x40, 4);
    memory.store32(kData, piece(0, 0, -2));
    memory.store32(kData + 8, piece(1, 2, 0));
    memory.store32(kData + 0x10, piece(2, 0, 2));
    memory.store32(kData + 0x18, piece(3, -2, 0));
    check(tap(0, -2, nothing) == Buttons{0x1000} && tap(2, 0, nothing) == Buttons{0x2000} && tap(0, 2, nothing) == Buttons{0x4000} && tap(-2, 0, nothing) == Buttons{0x8000},
          "the lamps of the sequence are its buttons");
    check(tap(4, 3, nothing).empty(), "and nothing beside them");

    open(14);
    check(frame(true, 1, 1).x == 128 && frame(true, 1.5F, 1).x > 170 && frame(true, 1.5F, 1).y == 128, "evasion: a stick begins under the finger");
    check(frame(true, 5, 1).x == 255 && frame(true, 4.5F, 1).x == 255 && frame(true, 1.5F, 1).x < 200, "its middle stays there when the finger goes too far");
    (void)frame(true, 5, 1);
    check(boards.stick() && std::abs(boards.stick()->x - (240 + 32.8F)) < 0.1F && std::abs(boards.stick()->knob_x - boards.stick()->x - 36) < 0.1F, "and the knob at the edge");
    check(frame(false).x == 128, "and it is let go with the finger");

    open(5);
    memory.store32(kData + 4, 2);
    for (std::uint32_t i = 0; i < 2; ++i) {
        memory.store32(kData + 0xC + i * 0x14, piece(i, static_cast<float>(i) * 3, 0));
        memory.store32(kData + 0xC + i * 0x14 + 8, 6);  // column
        memory.store32(kData + 0xC + i * 0x14 + 12, i);  // row
    }
    const auto rails = [&](std::uint32_t junction) { return kData + 0x6E0 + (junction * 13 + 6) * 4; };
    const auto train = [&](std::uint32_t button) {
        if (button == 0x20) memory.store32(kData + 8, chosen());
        else memory.store32(rails(memory.load32(kData + 8)), memory.load32(rails(memory.load32(kData + 8))) ^ 3);
    };
    check(tap(3, 0, train) == Buttons{0x20, 0x4000} && memory.load32(kData + 8) == 1, "train: the cursor goes to the junction, then it turns");
    check(tap(3, 0, train) == Buttons{0x4000}, "at once when it is already there");
    int switched = 0;
    std::uint32_t before_press = 0;
    for (int i = 0; i < 200; ++i) {  // three quick taps
        const std::uint32_t now = frame(i < 24 && i % 8 < 3, 3, 0).buttons;
        if (now == 0x4000 && before_press == 0) ++switched, train(now);
        before_press = now;
    }
    check(switched == 3, "each tap switches it once, also when they are quick");
    const auto refused = tap(0, 0, [&](std::uint32_t button) { if (button == 0x20) train(button); });
    check(refused.size() > 3 && refused.size() < 12, "it insists for a moment when the game does not listen");
    check(tap(3, 0, nothing) == Buttons{0x20} && memory.load32(0x088005BC) == 0, "and gives up when the cursor does not move");

    open(1);
    memory.store32(kData + 0x28, 2);
    for (std::uint32_t i = 0; i < 2; ++i) memory.store32(kData + 0x30 + i * 0x20, piece(i, static_cast<float>(i) * 3, 0));
    const auto ball = [&](std::uint32_t button) {
        if (button == 0x20) memory.store32(kData + 0xE4, chosen());
        else memory.store8(kData + 0xE8, memory.load8(kData + 0xE8) == 0 ? 1 : 0);
    };
    check(tap(3, 0, ball) == Buttons{0x20, 0x4000} && memory.load32(kData + 0xE4) == 1, "a ball is taken");
    (void)frame(true, 0, 0);
    check(frame(true, 0.3F, 0).x > 140 && frame(true, 0.3F, 0).x < 180 && frame(true, 0.6F, 0).x > 180, "the board leans as much as the finger moves");
    for (int i = 0; i < 5; ++i) check(frame(false).buttons == 0, "and the ball stays taken");
    check(tap(-2, 2, ball) == Buttons{0x4000} && memory.load8(kData + 0xE8) == 0, "a tap puts it down");
    const auto ball_at = [&](std::uint32_t i) { return memory.load32(kData + 0x30 + i * 0x20); };
    for (std::uint32_t i = 0; i < 2; ++i) {
        memory.store8(kNodes + i * 0x1000 + 0x4AC, 1);
        memory.store8(ball_at(i) + 0x80, 1);
        memory.store8(kNodes + i * 0x1000 + 0x80, 0);  // says nothing: some balls have 0 there
    }
    check(tap(-4, 3, ball) == Buttons{0x20} && memory.load32(kData + 0xE4) == 0, "beside the balls, a tap goes to the next one");
    check(tap(-4, 3, ball) == Buttons{0x20} && memory.load32(kData + 0xE4) == 1, "and around");
    memory.store8(kNodes + 0x4AC, 0);
    check(tap(-4, 3, ball).empty(), "but not to one that the game does not let choose");
    memory.store8(kNodes + 0x4AC, 1);
    memory.store8(ball_at(0) + 0x80, 0);
    check(tap(-4, 3, ball).empty(), "nor to one that is gone");
    std::uint32_t pressed = 0;
    for (int i = 0; i < 12; ++i) {
        const std::uint32_t now = frame(true, -4 + std::min(static_cast<float>(i) * 0.1F, 0.5F), 3).buttons;
        if (now != 0 && pressed == 0) ball(now);
        pressed |= now;
    }
    check(pressed == 0x4000 && memory.load32(kData + 0xE4) == 1 && memory.load8(kData + 0xE8) == 1, "a drag beside the balls takes the selected one");
    check(boards.stick() && std::abs(boards.stick()->x - (240 - 4 * 32.8F)) < 0.1F && boards.stick()->knob_x > boards.stick()->x + 10, "the stick is where the finger came down");
    (void)frame(false);
    check(!boards.stick(), "and goes away with the finger");

    open(3);
    memory.store32(kData + 0x10, 4);
    memory.store32(kData + 0x8C, 0xFFFFFFFF);
    const auto at_card = [](int card) { return (30 + static_cast<float>(card) * 30 - 240) / 32.8F; };
    constexpr float kCards = 115 / 32.8F, kPlay = 81 / 32.8F;
    check(tap(at_card(2), kCards, nothing) == Buttons{0x4000} && memory.load32(kData + 0x94) == 2, "robot: a card");
    check(tap(at_card(4), kCards, nothing).empty(), "only as many as there are");
    check(tap(at_card(0), kPlay, nothing) == Buttons{0x4000} && memory.load32(kData + 0x94) == 0xFFFFFFFF, "PLAY");
    for (int i = 0; i < 20; ++i) (void)frame(true, at_card(i < 10 ? 1 : 3), kCards);
    check(memory.load32(kData + 0x94) == 1, "a card is taken by the finger");
    check(tap(100, 100, nothing).empty() && memory.load32(kData + 0x94) == 1, "a drag ends where the finger is lifted");
    memory.store8(kData + 4, 1);
    check(!boards.robot_moves() && tap(at_card(0), kCards, nothing).empty() && boards.robot_moves(), "no cards while the robot moves");

    open(9);
    memory.store32(kData + 0x304, 3);
    for (std::uint32_t i = 0; i < 3; ++i) memory.store32(kData + 4 + i * 0x18, piece(i, static_cast<float>(i) * 2, 0));
    memory.store32(kData + 0x630, 0xFFFFFFFF);
    const auto pairs = [&](std::uint32_t button) {
        if (button == 0x20) memory.store32(kData, chosen());
        else memory.store32(kData + 0x630, memory.load32(kData + 0x630) == 0xFFFFFFFF ? memory.load32(kData) : 0xFFFFFFFF);
    };
    check(tap(4, 0, pairs) == Buttons{0x20, 0x4000} && memory.load32(kData + 0x630) == 2, "matching pairs: a card is turned");
    check(tap(2, 0, pairs) == Buttons{0x20, 0x4000} && memory.load32(kData + 0x630) == 0xFFFFFFFF, "then the second one");
    check(tap(3, 2, pairs).empty(), "nothing beside them");

    open(13);
    memory.store32(kData + 0xC0, 9);
    for (std::uint32_t i = 0; i < 9; ++i) memory.store32(kData + i * 0xC, piece(i, static_cast<float>(i % 3) * 2 - 2, static_cast<float>(i / 3) * 2 - 2));
    memory.store32(kData + 0xC4, 1);
    memory.store32(kData + 0xC8, 1);
    const auto cups = [&](std::uint32_t button) {
        const std::uint32_t cursor = kData + ((button & 0xA0) != 0 ? 0xC4 : 0xC8);
        if (button == 0x4000) memory.store8(kNodes + (memory.load32(kData + 0xC8) * 3 + memory.load32(kData + 0xC4)) * 0x1000 + 0x4AD, 0);
        else memory.store32(cursor, memory.load32(cursor) + ((button & 0x60) != 0 ? 1 : ~0u));
    };
    check(tap(2, -2, cups).empty(), "moving cups: nothing while they move");
    memory.store8(kData + 0x160, 1);
    check(tap(2, -2, cups) == Buttons{0x20, 0x10, 0x4000}, "then the cup under the finger");
    check(tap(-2, -2, cups) == Buttons{0x80, 0x80, 0x4000}, "as many steps as it needs");

    open(2);
    check(tap(4, 3, nothing) == Buttons{0x4000}, "nodes: Cross, wherever the finger is");

    open(17);
    // Fifteen cells by eleven, the robot in the middle and a wall on its right.
    memory.store32(kData + 0xAC, 7);
    memory.store32(kData + 0xB0, 5);
    for (int row = 1; row < 11; ++row) memory.store8(kData + static_cast<std::uint32_t>(row * 15 + 8), 1);
    check(frame(true, 3, 0).buttons == 0x10 && frame(false).buttons == 0x10, "maze: around the wall, also when the finger is lifted");
    memory.store32(kData + 0xB0, 0);
    check(frame(false).buttons == 0x20, "then right");
    memory.store32(kData + 0xAC, 10);
    memory.store32(kData + 0xB0, 5);
    check(frame(false).buttons == 0 && frame(false).buttons == 0, "and it stops there");
    memory.store32(kData + 0xAC, 7);
    check(frame(true, 0.9F, 0).buttons == 0, "a wall beside it is as near as it gets");
    (void)frame(false);
    for (int row = 1; row < 11; ++row) memory.store8(kData + static_cast<std::uint32_t>(row * 15 + 8), 0);
    memory.store32(kData + 0xA8 + 0xC, 3);
    memory.store32(kData + 0xA8 + 0x20, 1);  // it looks right and turns up
    check(frame(true, 3, -2).buttons == 0x10, "of two equal ways, the one it is turning to");
    memory.store32(kData + 0xA8 + 0xC, 0);
    memory.store32(kData + 0xA8 + 0x20, ~0u);
    check(frame(true, 3, -2).buttons == 0x20, "to the other side too");
    memory.store32(kData + 0xA8 + 0x20, 0);
    memory.store32(kData + 0xAC, 13);
    check(frame(true, 9, 0).buttons == 0x20, "beside the board counts as its edge");
    memory.store32(kData + 0xAC, 14);
    (void)frame(false);

    open(0);
    memory.store32(kData + 0x348, 3);
    const auto mirror = [&](std::uint32_t number, std::uint32_t kind, int column, int row) {
        const std::uint32_t at = kData + 8 + number * 0x34;
        memory.store32(at, kind);
        memory.store32(at + 4, piece(number, static_cast<float>(column - 7), static_cast<float>(row - 3)));
        memory.store32(at + 8, static_cast<std::uint32_t>(column));
        memory.store32(at + 12, static_cast<std::uint32_t>(row));
        memory.store32(kData + 0x1044 + static_cast<std::uint32_t>(row * 15 + column) * 4, 3);
    };
    mirror(0, 1, 7, 3);
    mirror(1, 2, 10, 3);
    mirror(2, 0, 4, 3);
    memory.store32(kData + 0x103C, 1);
    memory.store32(kData + 0xFDC, piece(3, -6, 0));
    const auto mirrors = [&](std::uint32_t button) {
        const std::uint32_t at = kData + 8 + memory.load32(kData) * 0x34;
        const bool taken = memory.load8(kData + 4) != 0;
        if (button == 0x4000) memory.store8(kData + 4, taken ? 0 : 1);
        else if (!taken) memory.store32(kData, chosen());
        else if (memory.load32(at) == 2) memory.store32(at + 16, memory.load32(at + 16) + 1);
        else if (button == 0x20 || button == 0x80) memory.store32(at + 8, memory.load32(at + 8) + (button == 0x20 ? 1 : ~0u));
        else memory.store32(at + 12, memory.load32(at + 12) + (button == 0x40 ? 1 : ~0u));
    };
    check(tap(3, 0, mirrors) == Buttons{0x20, 0x4000, 0x20} && memory.load32(kData) == 1, "mirrors: a round base is selected and turns");
    check(tap(3, 0, mirrors) == Buttons{0x20}, "it turns again");
    check(tap(0, 0, mirrors) == Buttons{0x4000, 0x20, 0x4000} && memory.load32(kData) == 0, "a square one is taken instead");
    const auto steps = tap(2, 1, mirrors);
    check(steps.size() == 3 && memory.load32(kData + 0x10) == 9 && memory.load32(kData + 0x14) == 4, "and goes to the cell that is touched");
    check(tap(-3, 0, mirrors).empty(), "a fixed one does nothing");
    check(frame(true, -6, 0).buttons == 0x2000 && frame(true, -5, 0).buttons == 0x2000 && frame(false).buttons == 0, "a laser charges while it is held");

    open(8);
    // The crank, a gear to move and a fixed one.
    memory.store32(kData + 0x5A4, 3);
    const auto gear = [&](std::uint32_t number, int column, int row, std::uint8_t loose) {
        const std::uint32_t at = kData + 0xA4 + number * 0x28;
        memory.store32(at, piece(number, static_cast<float>(column - 7), static_cast<float>(row - 3)));
        memory.store32(at + 4, static_cast<std::uint32_t>(column));
        memory.store32(at + 8, static_cast<std::uint32_t>(row));
        memory.store8(at + 0x14, loose);
        memory.store32(kData + 0x5CC + static_cast<std::uint32_t>(row * 15 + column) * 4, 2);
    };
    gear(0, 10, 6, 0);
    gear(1, 7, 3, 1);
    gear(2, 4, 3, 0);
    const auto pulleys = [&](std::uint32_t button) {
        const std::uint32_t at = kData + 0xA4 + memory.load32(kData + 0x5BC) * 0x28;
        const bool taken = memory.load8(kData + 0x5C0) != 0;
        if (button == 0x4000) memory.store8(kData + 0x5C0, taken ? 0 : 1);
        else if (!taken) memory.store32(kData + 0x5BC, chosen());
        else if (button == 0x20 || button == 0x80) memory.store32(at + 4, memory.load32(at + 4) + (button == 0x20 ? 1 : ~0u));
        else memory.store32(at + 8, memory.load32(at + 8) + (button == 0x40 ? 1 : ~0u));
    };
    check(memory.load32(kData + 0x5BC) == 0 && memory.load8(kData + 0x5C0) == 0, "pulleys: the crank is selected and not taken");
    check(tap(-5, 2, pulleys) == Buttons{0x4000} && memory.load8(kData + 0x5C0) == 1, "a finger anywhere takes it");
    (void)frame(true, -5, 2);
    check(frame(true, -4, 2).x > 200 && boards.stick(), "and turns it");
    (void)frame(false);
    boards.leave(memory);
    memory.store8(kData + 0x5C0, 0);
    check(tap(0, 0, pulleys) == Buttons{0x20, 0x4000} && memory.load32(kData + 0x5BC) == 1, "a gear is taken");
    memory.store8(kData + 0x5C0, 0);
    check(tap(1, 0, pulleys) == Buttons{0x4000, 0x20} && memory.load32(kData + 0xCC + 4) == 8, "one that is only selected goes too");
    memory.store32(kData + 0xCC + 4, 7);
    check(tap(2, -1, pulleys).size() == 3 && memory.load32(kData + 0xCC + 4) == 9 && memory.load32(kData + 0xCC + 8) == 2, "and goes to the cell that is touched");
    check(tap(-3, 0, pulleys).empty(), "a fixed one stays where it is");
    check(tap(3, 3, pulleys) == Buttons{0x4000, 0x20, 0x4000} && memory.load32(kData + 0x5BC) == 0, "then the crank");
    (void)frame(true, -4, 0);
    check(frame(true, -3, 0).x > 200 && frame(true, -4, 1).y > 200, "which turns with a stick anywhere on the picture");
    check(boards.stick() && std::abs(boards.stick()->x - (240 - 4 * 32.8F)) < 0.1F, "that is drawn where the finger came down");
    for (int i = 0; i < 40; ++i) check(frame(false).buttons == 0, "it stays in the hand");
    memory.store32(kPieces + 1 * 0x2000 + 0x30, std::bit_cast<std::uint32_t>(2.0F));
    memory.store32(kPieces + 1 * 0x2000 + 0x38, std::bit_cast<std::uint32_t>(-1.0F));
    check(tap(-5, 2, pulleys).empty(), "a tap beside the gears does nothing");
    check(tap(2, -1, pulleys) == Buttons{0x4000, 0x20, 0x4000} && memory.load32(kData + 0x5BC) == 1, "and one on a gear takes that");
    boards.leave(memory);
}

void test_menu_touch(psprecomp::Runtime& rt) {
    psprecomp::GuestMemory& memory = rt.memory();
    constexpr std::uint32_t kMenu = 0x08C10000, kData = 0x08D00000, kEntries = 0x08D10000, kObjects = 0x08C18000, kObject = 0x08D20000;
    const auto put = [&](std::uint32_t address, float value) { memory.store32(address, std::bit_cast<std::uint32_t>(value)); };
    // As the game leaves it in memory: name, anchor, place, align, then the entries above, below, left and right.
    std::uint32_t count = 0;
    const auto add = [&](std::uint32_t name, bool open, std::uint32_t anchor, float x, float y, std::uint32_t align, std::array<std::uint32_t, 4> links) {
        const std::uint32_t at = kEntries + count * 0x1B8;
        memory.store32(at, open ? 0x41F : 0x41D);
        memory.store32(at + 0x4, anchor);
        memory.store32(at + 0x8, name);
        put(at + 0x10, x);
        put(at + 0x24, y);
        put(at + 0xC4, 1);
        put(at + 0xD0, 0);
        memory.store32(at + 0x140, align);
        for (std::uint32_t i = 0; i < 4; ++i) memory.store32(at + 0x168 + i * 4, links[i]);
        memory.store32(kData + 0x7C64 + count * 4, at);
        memory.store32(kData + 0x7D20, ++count);
    };
    const auto open_menu = [&](std::uint32_t name) {
        memory.store32(kData, name);
        memory.store32(kData + 0x7D20, count = 0);
        memory.store32(kData + 0x7D3C, 0);
    };
    const auto select = [&](std::uint32_t name) {
        for (std::uint32_t i = 0; i < count; ++i)
            if (memory.load32(kEntries + i * 0x1B8 + 8) == name) memory.store32(kData + 0x7D3C, i);
    };
    memory.store32(kMenu + 0x20, 0x089864D0);
    memory.store32(kMenu + 0x24, kData);
    memory.store32(kObjects, 0x41738A68);
    memory.store32(kObjects + 4, 0x773BBCDE);
    memory.store32(kObjects + 8, 0x783359B2);

    bomb2k5::MenuTouch menus;
    const auto frame = [&](bool finger, float x, float y) {
        bomb2k5::Pad pad;
        pad.finger = finger, pad.finger_x = x, pad.finger_y = y;
        menus.apply(memory, pad);
        return pad.buttons;
    };
    using Buttons = std::vector<std::uint32_t>;
    // What a tap presses. The game answers a direction by selecting the entry of that link.
    const auto play = [&](int frames, const auto& finger) {
        Buttons buttons;
        std::uint32_t before = 0;
        for (int i = 0; i < frames; ++i) {
            const auto [down, x, y] = finger(i);
            const std::uint32_t now = frame(down, x, y);
            if (now != 0 && before == 0) {
                buttons.push_back(now);
                const std::uint32_t at = kEntries + memory.load32(kData + 0x7D3C) * 0x1B8;
                const std::uint32_t link = now == 0x10 ? 0 : now == 0x40 ? 1 : now == 0x80 ? 2 : now == 0x20 ? 3 : 4;
                if (link < 4 && memory.load32(kData) != 0 && memory.load32(at + 0x168 + link * 4) != 0) select(memory.load32(at + 0x168 + link * 4));
            }
            before = now;
        }
        return buttons;
    };
    using Finger = std::tuple<bool, float, float>;
    const auto tap = [&](float x, float y) { return play(120, [&](int i) { return Finger{i < 4, x, y}; }); };

    open_menu(1);
    add(10, true, 0, 0, -0.1F, 34, {0, 11, 0, 0});
    add(11, true, 0, 0, 0, 34, {10, 12, 0, 0});
    add(12, true, 6, -0.1F, 0.7F, 36, {11, 13, 0, 0});  // right of the screen, from the top
    add(13, false, 0, 0, 0.35F, 34, {12, 0, 0, 0});     // grey
    add(0x536E4DD3, true, 8, 0.52F, -0.052F, 33, {});
    for (int i = 0; i < 60; ++i) frame(false, 0, 0);
    check(menus.name() == "Menu", "a menu is found");
    check(tap(240, 109) == Buttons{0x4000}, "the selected entry is chosen at once");
    check(tap(440, 190) == Buttons{0x40, 0x40, 0x4000}, "another one after the steps to it, also at the edge of the screen");
    check(tap(240, 231).empty() && tap(40, 20).empty(), "nothing for a grey entry or an empty place");
    check(tap(400, 257) == Buttons{0x1000}, "BACK");
    check(play(60, [](int) { return Finger{true, 240, 109}; }) == Buttons{0x10, 0x10}, "a finger that stays down only selects");
    check(play(60, [](int) { return Finger{false, 0, 0}; }) == Buttons{0x4000}, "and chooses when it is lifted");
    put(kEntries + 0xD0, 2);
    check(tap(240, 109).empty(), "a menu that is appearing does not listen");
    put(kEntries + 0xD0, 0);
    check(play(60, [](int) { return Finger{false, 0, 0}; }) == Buttons{0x4000}, "the tap waits for it");

    open_menu(2);
    add(20, true, 0, 0.15F, 0.1F, 34, {0, 0, 21, 0});
    add(21, true, 0, -0.15F, 0.1F, 34, {0, 0, 0, 20});
    frame(false, 0, 0);
    check(tap(199, 163) == Buttons{0x80, 0x4000}, "YES, beside NO");
    check(tap(281, 163) == Buttons{0x20, 0x4000}, "and NO");

    open_menu(3);
    add(30, true, 0, 0, 0, 34, {});
    frame(false, 0, 0);
    check(tap(240, 200) == Buttons{0x8}, "a text without choices: Start");

    open_menu(0x344B979C);
    add(0x536E4DD3, true, 8, 0.52F, -0.052F, 33, {});
    put(kData + 0x7D4C, 1);
    frame(false, 0, 0);
    frame(true, 200, 133);
    check(frame(true, 200, 133) == 0x80, "the volume goes to the finger");
    put(kData + 0x7D4C, 0.27F);
    for (int i = 0; i < 8; ++i) frame(true, 200, 133);  // the end of that press
    check(play(60, [](int i) { return Finger{i < 30, 200, 133}; }).empty(), "and stops there");

    // SELECT PROFILE, with three names of which only the second is used.
    constexpr std::uint32_t kProfiles = 0x08C1C000, kNames = kProfiles + 0x5C;
    const auto name = [&](std::uint32_t slot, std::string_view text) {
        for (std::uint32_t i = 0; i <= text.size(); ++i) memory.store8(kNames + slot * 0x100 + i, i < text.size() ? static_cast<std::uint8_t>(text[i]) : 0);
    };
    const auto profiles = [&] {
        open_menu(0xF647CF26);
        add(0x72E90C92, true, 0, 0.3F, -0.3F, 33, {0, 0x72E90C93, 0, 0});
        add(0x72E90C93, true, 0, 0.3F, -0.25F, 33, {0x72E90C92, 0x72E90C94, 0, 0});
        add(0x72E90C94, true, 0, 0.3F, -0.2F, 33, {0x72E90C93, 0, 0, 0});
    };
    const auto wait = [](int) { return Finger{false, 0, 0}; };
    memory.store32(0x0897EA8C, kProfiles);
    memory.store32(kProfiles + 0x20, 0x08986330);
    name(0, "_emptyslot");
    name(1, "Ann");
    name(2, "Bob");
    profiles();
    check(play(60, wait).empty(), "with two profiles the player chooses");
    name(2, "_emptyslot");
    check(play(28, wait) == Buttons{0x40, 0x4000}, "the only profile is chosen alone");
    memory.store32(kData, 1);
    frame(false, 0, 0);
    profiles();
    check(play(60, wait).empty(), "but not when the player comes back to it from the main menu");
    memory.store32(kData, 1);
    frame(false, 0, 0);
    menus.leave();  // a puzzle was played
    profiles();
    check(play(28, wait) == Buttons{0x40, 0x4000}, "after a game it is chosen again");
    menus = {};
    for (int i = 0; i < 60; ++i) (void)frame(i == 50, 20, 20);
    memory.store32(0x0897EA8C, 0);

    memory.store32(kData, 0);
    frame(false, 0, 0);
    check(menus.name().empty() && tap(240, 136).empty(), "nothing while loading");
    memory.store32(kObjects + 0x48, kObject);
    memory.store32(kObject + 0x20, 0x08986918);
    frame(false, 0, 0);
    check(menus.name() == "Bomb", "the bomb from outside");
    check(tap(240, 136) == Buttons{0x4000}, "its middle opens the module");
    check(tap(40, 136) == Buttons{0x80} && tap(440, 136) == Buttons{0x20} && tap(240, 30) == Buttons{0x10} && tap(240, 240) == Buttons{0x40}, "its sides are the arrows");
    check(play(120, [](int i) { return Finger{i < 20, 240, 136 - 2.5F * static_cast<float>(i)}; }) == Buttons{0x40}, "it follows a finger that drags it");
    memory.store32(kObjects + 0xAC, kObject + 0x100);
    memory.store32(kObject + 0x120, 0x0898A6E4);
    frame(false, 0, 0);
    check(menus.name() == "Scene" && tap(240, 136).empty(), "a scene is only skipped with the button");
    for (const std::uint32_t at : {kMenu + 0x20, kObjects, kObjects + 0x48, kObjects + 0xAC}) memory.store32(at, 0);
}

void test_name(psprecomp::Runtime& rt) {
    {
        SystemKeyboard automatic(rt, "", 11, 10);
        check(automatic.status() == 1 && automatic.status() == 2 && automatic.status() == 3, "nobody to ask: it closes at once");
        check(automatic.result() == 2 && automatic.text() == "Player", "with the default name");
        SystemKeyboard kept(rt, "Ann", 11, 10);
        kept.status();
        kept.status();
        check(kept.text() == "Ann" && !bomb2k5::name_request(), "or the name it was given");
    }
    bomb2k5::let_player_type(true);
    {
        SystemKeyboard asked(rt, "Annabel", 6, 10);
        check(!bomb2k5::name_request(), "not before the game looks");
        asked.status();
        for (int i = 0; i < 100; ++i) check(asked.status() == 2, "it waits for the player");
        const auto request = bomb2k5::name_request();
        check(request && request->text == "Annab" && request->limit == 5, "the room of the game is the limit");
    }
    {
        SystemKeyboard proposed(rt, "Player", 11, 10);
        proposed.status();
        check(bomb2k5::name_request() && bomb2k5::name_request()->text.empty(), "our own default is not a text to delete");
    }
    check(SystemKeyboard(rt, "", 11, 10).answer("  Dr. No\xC3\xA8 7 ") == "Dr. No 7", "spaces around and unknown letters go");
    check(SystemKeyboard(rt, "", 11, 10).answer("A very long name") == "A very lon", "and what is too long");
    check(SystemKeyboard(rt, "Ann", 11, 10).answer("   ") == "Player", "nothing is the default name");
    check(SystemKeyboard(rt, "Ann", 11, 10).answer(std::nullopt) == "result 1", "the player can give up");
    check(!bomb2k5::name_request(), "nothing is asked any more");
    bomb2k5::let_player_type(false);
}

}  // namespace

int main() {
    psprecomp::Runtime rt;
    auto& memory = rt.memory();
    bomb2k5::install_smart_bomb(rt);

    const auto devctl = [&](std::uint32_t command) {
        memory.store32(kOut, 0xDEAD);
        call(rt, "IoFileMgrForUser", 0x54F5FB11, {0, command, kIn, 4, kOut, 4});
        return memory.load32(kOut);
    };
    check(devctl(0x02025801) == 4, "the Memory Stick driver is ready");
    check(devctl(0x02025806) == 1, "a Memory Stick is inserted");
    memory.store32(kIn, kOut);
    check(devctl(0x02425818) == 0x8000 && memory.load32(kOut + 12) == 512, "the Memory Stick has free space");

    memory.store32(kIn, 2'500'000);
    memory.store32(kIn + 4, 0);
    call(rt, "ThreadManForUser", 0xBA6B92E2, {kIn, kOut, kOut + 4});
    check(memory.load32(kOut) == 2 && memory.load32(kOut + 4) == 500'000, "clock to seconds and microseconds");
    call(rt, "ThreadManForUser", 0xBA6B92E2, {kIn, 0, kOut + 4});
    check(memory.load32(kOut + 4) == 2'500'000, "clock to microseconds only");

    const std::uint32_t id = call(rt, "ModuleMgrForUser", 0x977DE386, {kIn, 0, 0});
    check(static_cast<std::int32_t>(id) > 0, "a library loads");
    check(call(rt, "ModuleMgrForUser", 0x50F0C1EC, {id, 0, 0, 0, 0}) == id, "and starts");

    // The name of a new profile.
    check(call(rt, "sceUtility", 0x34B78343, {1, kOut, 128}) == 0 && memory.read_c_string(kOut, 128) == "Player",
          "the PSP has an owner");
    check(call(rt, "sceUtility", 0x34B78343, {1, kOut, 3}) != 0, "a short buffer is refused");
    test_name(rt);
    test_menu_touch(rt);

    // The host's own answers: a read starts, and every question says that it is finished.
    const char* io = "IoFileMgrForUser";
    for (const std::uint32_t nid : {0xA0B5A7C2u, 0x3251EA56u})
        rt.register_hle(io, nid, [](psprecomp::Runtime&, psprecomp::AllegrexContext& ctx) {
            ctx.set_gpr(2, 0);
            ctx.pc = ctx.gpr[31];
        });
    const auto file_call = [&](std::uint32_t nid) {
        auto& ctx = rt.cpu();
        ctx.set_gpr(31, kReturn);
        ctx.set_gpr(4, 7);
        bomb2k5::call_system(rt, io, nid, ctx);
        return ctx.gpr[2];
    };
    check(file_call(0x3251EA56) == 0x8002032A, "no read was started");
    file_call(0xA0B5A7C2);
    check(file_call(0x3251EA56) == 0, "a finished read is reported");
    check(file_call(0x3251EA56) == 0x8002032A, "but only once");

    // An immediate read: the caller sleeps first, then the same call is made again and reads.
    std::uint32_t slept = 0;
    std::uint32_t read_from = 0;
    rt.register_hle("ThreadManForUser", 0xCEADEB47, [&](psprecomp::Runtime&, psprecomp::AllegrexContext& ctx) {
        slept = ctx.gpr[4];
        ctx.set_gpr(2, 0);
        ctx.pc = ctx.gpr[31];
    });
    rt.register_hle(io, 0x6A638D83, [&](psprecomp::Runtime&, psprecomp::AllegrexContext& ctx) {
        read_from = ctx.gpr[4];
        ctx.set_gpr(2, ctx.gpr[6]);
        ctx.pc = ctx.gpr[31];
    });
    constexpr std::uint32_t kStub = 0x08900000;
    auto& ctx = rt.cpu();
    ctx.pc = kStub;
    ctx.set_gpr(4, 7);
    ctx.set_gpr(6, 16384);
    ctx.set_gpr(31, kReturn);
    bomb2k5::call_system(rt, io, 0x6A638D83, ctx);
    check(slept > 2000 && read_from == 0 && ctx.pc == kStub, "a read takes time before anything is read");
    bomb2k5::call_system(rt, io, 0x6A638D83, ctx);
    check(read_from == 7 && ctx.gpr[2] == 16384 && ctx.pc == kReturn, "then it reads and returns");

    check(!bomb2k5::take_movie_picture(), "no movie yet");
    ctx = {};
    ctx.set_gpr(31, kReturn);
    bomb2k5::call_system(rt, "sceMpeg", 0x0E3C2E9D, ctx);
    check(bomb2k5::take_movie_picture() && !bomb2k5::take_movie_picture(), "a picture of a movie counts once");

    // The cheats touch nothing unless they recognise the code.
    check(!bomb2k5::install_cheats(memory) && memory.load32(0x0881FABC) == 0, "unknown code is left alone");
    memory.store32(0x0881FABC, 0x27BDFF90);
    memory.store32(0x0881FAC0, 0xAFB00044);
    memory.store32(0x0881B450, 0x27BDFF90);
    memory.store32(0x0881B454, 0xAFB00054);
    check(bomb2k5::install_cheats(memory), "known code is accepted");
    check(memory.load32(0x0881FABC) == 0x0A200080, "the update goes through the cheat");  // j 0x08800200

    test_quick_loading(rt);
    test_piece_choice(rt);
    test_board_touch(rt);

    // A finger on the picture. The game's code would leave the module there at every update.
    constexpr std::uint32_t kModule = 0x08E00000, kPuzzleObject = kModule + 0x20, kPiece = 0x08E10000, kDetector = 0x08E20000;
    const auto put = [&](std::uint32_t address, std::initializer_list<float> values) {
        for (const float value : values) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &value, sizeof bits);
            memory.store32(address, bits);
            address += 4;
        }
    };
    put(kPuzzleObject + 0x580, {0, 5.7F, 4.6F, 1, 0, 0.9063F, -0.4226F, 0});  // the camera of the first Wires
    for (std::uint32_t i = 0; i < 6; ++i) {  // two rows of three tiles, the last with the smallest x
        memory.store32(kPuzzleObject + 0x1234 + i * 0x20, kPiece + i * 0x100);
        put(kPiece + i * 0x100 + 0x30, {2 - static_cast<float>(i % 3), 0, 1 - static_cast<float>(i / 3)});
    }
    bomb2k5::DirectTouch direct;
    const auto touch = [&](bool finger, float x, float y) {
        memory.store32(0x088002F4, kModule);
        bomb2k5::Pad pad;
        pad.finger = finger, pad.finger_x = x, pad.finger_y = y;
        direct.apply(memory, pad);
        return pad.buttons;
    };
    // The different buttons that follow. A direction takes the cursor, at `cursor`, to `next`, as the game would.
    const auto tap = [&](float x, float y, std::uint32_t cursor = 0, std::uint32_t next = 0) {
        std::vector<std::uint32_t> buttons;
        for (int i = 0; i < 60; ++i) {
            const auto now = touch(i < 4, x, y);
            if (cursor != 0 && (now & 0xF0) != 0) memory.store32(cursor, next);
            if (now != 0 && (buttons.empty() || buttons.back() != now)) buttons.push_back(now);
        }
        return buttons;
    };
    using Buttons = std::vector<std::uint32_t>;
    memory.store32(kPuzzleObject, 0x08987190);
    check(tap(338, 181) == Buttons{0x4000}, "the tile under the cursor turns at once");
    check(tap(285, 142, kPuzzleObject + 0x1230, 4) == Buttons{0x10, 0x4000}, "another one: to the one below it, a step up, then Cross");
    memory.store32(kPuzzleObject + 0x1230, 0);
    check(tap(285, 142) == Buttons{0x10} && memory.load32(kPuzzleObject + 0x1230) == 1, "no Cross where the cursor did not arrive");
    check(tap(20, 20).empty(), "nothing outside the board");
    memory.store32(kPuzzleObject + 0x1230, 4);
    std::uint32_t held = 0;
    for (int i = 0; i < 60; ++i) held |= touch(i < 40, 285, 142);
    check(held == 0x2000, "a long touch turns it the other way");
    memory.store32(kPuzzleObject, 0x08988460);
    put(kPuzzleObject + 0x580, {0, 8, 3, 1, 0, 0.8192F, -0.5736F, 0});
    memory.store32(kPuzzleObject + 0x135C, 9);
    memory.store32(kPuzzleObject + 0x1360, 0xFFFFFFFF);
    check(tap(269, 117, kPuzzleObject + 0x135C, 13) == Buttons{0x40, 0x4000}, "a cell of the lasers");
    check(direct.minigame() == "Hex", "the name of the puzzle");
    for (std::uint32_t i = 0; i < 3; ++i) memory.store32(kPuzzleObject + 0x13B0 + i * 4, kDetector + i * 0x1000);
    put(kDetector + 0x30, {0, 0, -2.598F});
    put(kDetector + 0x1030, {-2.25F, 0, 1.299F});
    put(kDetector + 0x2030, {2.25F, 0, 1.299F});
    check(touch(true, 285, 38) == 0x100, "beside a detector: L selects it");
    memory.store32(kPuzzleObject + 0x1360, 0);
    check(touch(true, 285, 38) == 0x20 && touch(true, 195, 38) == 0x80 && touch(true, 240, 38) == 0, "it goes to the finger");
    check(touch(false, 240, 38) == 0 && touch(false, 240, 38) == 0, "and stops there");
    memory.store32(kPuzzleObject + 0x1360, 1);
    check(touch(true, 143, 140) == 0x10 && touch(false, 0, 0) == 0x10, "the left one goes up, also after a quick touch");
    put(kDetector + 0x126C, {1});
    check(touch(false, 0, 0) == 0, "one step");
    check(touch(true, 269, 117) == 0x20, "a cell while a detector is selected: first back to the cells");
    memory.store32(kPuzzleObject + 0x1360, 0xFFFFFFFF);
    memory.store32(kPuzzleObject + 0x135C, 13);
    check(tap(269, 117) == Buttons{0x4000}, "then Cross");
    memory.store32(kPuzzleObject, 0x08987C50);
    memory.store32(kPuzzleObject + 0x14BC, kPiece);
    put(kPuzzleObject + 0x580, {0, 12, 12, 1, 0, 0.9239F, -0.3827F, 0});
    put(kPiece + 0x30, {0, 0, 4.5F});
    check(touch(true, 330, 200) == 0x20 && touch(true, 120, 200) == 0x80 && touch(true, 241, 200) == 0 && touch(false, 330, 200) == 0, "the mirror goes to the finger");
    put(kPuzzleObject + 0x14C8, {5});
    check(touch(true, 260, 200) == 0x80, "and brakes before it arrives");
    // Detonator Rods: two rods, the first in front.
    memory.store32(kPuzzleObject, 0x08987440);
    memory.store32(kPuzzleObject + 0x14E4, 2);
    memory.store32(kPuzzleObject + 0x14E8, 0);
    for (std::uint32_t i = 0; i < 2; ++i) {
        put(kPuzzleObject + 0x1234 + i * 0x1C, {-4.5F});
        memory.store32(kPuzzleObject + 0x123C + i * 0x1C, 1);
    }
    const auto stick = [&](bool finger, float x, float y) {
        memory.store32(0x088002F4, kModule);
        bomb2k5::Pad pad;
        pad.finger = finger, pad.finger_x = x, pad.finger_y = y;
        direct.apply(memory, pad);
        return pad.y;
    };
    touch(false, 0, 0);
    check(stick(true, 240, 60) == 128, "a finger on the rod may still be a swipe");
    for (int i = 0; i < 5; ++i) (void)stick(true, 240, 60);
    check(stick(true, 240, 60) == 255 && stick(true, 250, 90) == 255, "then the rod is pulled for as long as it stays");
    check(stick(false, 0, 0) == 128, "and no more");
    for (int i = 0; i < 10; ++i) check(stick(true, 100, 60) == 128, "beside the rod nothing is pulled");
    (void)stick(false, 0, 0);
    for (int i = 0; i < 10; ++i) (void)stick(true, 240, 200);
    memory.store32(kPuzzleObject + 0x123C, 0);
    check(stick(true, 240, 200) == 128 && stick(false, 0, 0) == 128, "nor when it is out");
    for (int i = 0; i < 10; ++i) (void)touch(false, 0, 0);
    check(tap(400, 160) == Buttons{0x20} && tap(80, 160) == Buttons{0x80} && tap(240, 160).empty(), "a tap beside it turns to the next one");
    check(tap(325, 160) == Buttons{0x20} && tap(150, 160) == Buttons{0x80} && tap(305, 160) == Buttons{0x20}, "also on the rods beside it");
    touch(true, 290, 150);
    check(touch(true, 200, 150) == 0x20 && tap(240, 160) == Buttons{0x20}, "a swipe turns with the finger");
    memory.store32(kPuzzleObject, 0x12345678);
    check(touch(false, 0, 0) == 0 && touch(true, 240, 136) == 0, "other puzzles ignore it");
    check(direct.minigame().empty(), "and have no name if unknown");

    // The seed of a bomb: puzzles get their own numbers, the rest of the game keeps its generator.
    check(!bomb2k5::install_bomb_seed(rt, 1234) && !rt.has_function(0x0886ECB8), "unknown code keeps its random numbers");
    for (const auto& [address, instruction] : {std::pair{0x0886ECB8u, 0x27BDFFF0u}, {0x0886ECBCu, 0x3C040898u}, {0x0886C444u, 0x27BDFFF0u},
                                               {0x0886C448u, 0xAFBF0000u}, {0x08816710u, 0x8C8420A0u}, {0x08816714u, 0x34020001u},
                                               {0x08816290u, 0x8C8420A0u}, {0x08816294u, 0x34020001u}})
        memory.store32(address, instruction);
    const auto jump = [&](std::uint32_t address) { rt.run(address, 1); };
    const auto ask = [&](std::uint32_t caller) {
        constexpr std::uint32_t kStack = 0x08900800;
        memory.store32(kStack, 0x0886C4B8);
        memory.store32(kStack + 20, caller);
        ctx.set_gpr(29, kStack);
        ctx.set_gpr(31, kReturn);
        jump(0x0886ECB8);
        return ctx.pc == kReturn ? std::optional(ctx.gpr[2]) : std::nullopt;
    };
    constexpr std::uint32_t kPuzzle = 0x0883697C, kSparks = 0x0887A124;
    const auto start_bomb = [&](std::uint32_t command) {
        ctx.set_gpr(4, kIn);
        memory.store32(kIn + 0x20A0, kOut);
        jump(command);
        check(ctx.gpr[4] == kOut && ctx.pc == command + 4, "the script goes on");
    };
    check(bomb2k5::install_bomb_seed(rt, 1234), "known code gets a seed");
    check(!ask(kPuzzle) && ctx.pc == 0x0886ECC0 && !bomb2k5::bomb_seed(), "nothing changes before a bomb");
    start_bomb(0x08816710);
    const auto first = ask(kPuzzle), second = ask(kPuzzle);
    check(first && second && *first != *second && *first < 0x80000000u, "a bomb gets its own numbers");
    check(!ask(kSparks), "sparks do not use them");
    start_bomb(0x08816290);
    check(ask(kPuzzle) == first && ask(kPuzzle) == second && bomb2k5::bombs_started() == 2, "the next bomb is the same");
    bomb2k5::install_bomb_seed(rt, {});
    start_bomb(0x08816710);
    check(bomb2k5::bomb_seed().value_or(0) >= 1 && *bomb2k5::bomb_seed() <= 999'999, "without a fixed seed it gets a short one");

    // Debug mode: the code counts only in the menus, which their music gives away.
    const auto enter = [](bomb2k5::KonamiCode& code, std::initializer_list<std::uint32_t> buttons, bool in_menu) {
        bool done = false;
        for (const std::uint32_t button : buttons) {
            done = code.feed(button, in_menu);
            code.feed(0, in_menu);
        }
        return done;
    };
    bomb2k5::KonamiCode code;
    check(enter(code, {0x10, 0x10, 0x40, 0x40, 0x80, 0x20, 0x80, 0x20, 0x2000, 0x4000}, true), "the code works");
    check(enter(code, {0x10, 0x10, 0x10, 0x40, 0x40, 0x80, 0x20, 0x80, 0x20, 0x2000, 0x4000}, true), "also after one more up");
    check(!enter(code, {0x10, 0x10, 0x40, 0x40, 0x20, 0x80, 0x80, 0x20, 0x2000, 0x4000}, true), "a wrong order does not");
    check(!enter(code, {0x10, 0x10, 0x40, 0x40, 0x80, 0x20, 0x80, 0x20, 0x2000, 0x4000}, false), "nor outside the menus");
    bomb2k5::MenuDetector detector;
    check(!detector.in_menu(memory), "no music, no menu");
    constexpr std::uint32_t kMusic = 0x08D82860;
    memory.store32(kMusic, 0x4CE09CCE);
    memory.store32(kMusic + 0x14, 0x0898C188);
    memory.store32(kMusic + 0x68, 44100);
    check(!detector.in_menu(memory), "music that does not play is a bomb");
    memory.store32(kMusic + 0x18, 2);
    check(detector.in_menu(memory), "music that plays is a menu");

    // The settings in the game's OPTIONS menu: a menu with AUDIO and HIGH SCORES, as the game leaves it in memory.
    constexpr std::uint32_t kMenu = 0x08C20F6C, kMenuData = 0x08C20FC0, kEntrySize = 0x1B8;
    const auto entry = [&](std::uint32_t i) { return kMenuData + 8 + i * kEntrySize; };
    memory.store32(kMenu + 0x20, 0x089864D0);
    memory.store32(kMenu + 0x24, kMenuData);
    memory.store32(kMenuData, 0x298DBD30);
    for (std::uint32_t i = 0; i < 2; ++i) {
        memory.store32(entry(i) + 8, i == 0 ? 0x2BDFF636 : 0x509F2961);
        memory.store32(kMenuData + 0x7C64 + i * 4, entry(i));
    }
    memory.store32(kMenuData + 0x7D20, 2);
    memory.store32(kMenuData + 0x7D24, 2);
    bomb2k5::OptionsMenu options;
    const auto frame = [&](std::uint32_t buttons, const char* text = "ONE OFF") {
        const auto change = options.update(memory, buttons, {{text}, {"SECOND LINE", false}, {"TWO"}});
        return std::pair{change, buttons};
    };
    for (int i = 0; i < 60; ++i) frame(0);
    check(memory.load32(kMenuData + 0x7D20) == 5 && memory.load32(kMenuData + 0x7D24) == 5, "the rows are added once");
    const std::uint32_t one = memory.load32(entry(2) + 8), two = memory.load32(entry(4) + 8);
    check(memory.load32(entry(1) + 0x16C) == one && memory.load32(entry(2) + 0x168) == 0x509F2961, "below HIGH SCORES");
    check(memory.load32(entry(2) + 0x16C) == two && memory.load32(entry(4) + 0x168) == one, "the second line is not a stop");
    const auto shown = [&] {
        const std::uint32_t table = memory.load32(0x08982E84);
        std::string text;
        for (std::uint32_t at = table + 8 + memory.load32(table + 4) * 8 + memory.load32(table + 12); memory.load8(at) != 0; ++at)
            text += static_cast<char>(memory.load8(at));
        return text;
    };
    check(shown() == "ONE OFF", "the game finds the text");
    check(frame(0x4000).second == 0x4000, "Cross on AUDIO is the game's");
    frame(0);
    memory.store32(kMenuData + 0x7D3C, 4);
    const auto pressed = frame(0x4040, "ONE ON");
    check(pressed.first && pressed.first->row == 2 && pressed.first->by == 1 && pressed.second == 0x40, "Cross on a row is ours");
    check(shown() == "ONE ON", "a new value shows");
    check(!frame(0x4000).first && frame(0x4000).second == 0, "and counts once while held");
    memory.store32(kMenuData, 0x12345678);
    check(!frame(0).first && frame(0x4000).second == 0x4000, "other menus are left alone");

    // The simulated clock of automatic tests: only the guest's work moves it, and the date is always the same.
    {
        pspweb::Kernel kernel(rt);
        kernel.use_simulated_clock();
        const std::uint64_t now = kernel.now_us();
        const std::uint64_t date = pspweb::unix_time_us();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        check(kernel.now_us() == now && pspweb::unix_time_us() == date, "simulated time stands still while nothing runs");
        kernel.frame(0.0);
        check(kernel.now_us() == now + 16'683 && pspweb::unix_time_us() == date + 16'683, "and moves by one vblank per frame");
    }
    pspweb::Kernel real(rt);
    const std::uint64_t before_sleep = real.now_us();
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
    check(real.now_us() > before_sleep, "the next kernel has a real clock again");

    // Debug mode opens every mode, only in what is really a profile.
    constexpr std::uint32_t kHolder = 0x08C00000;
    constexpr std::uint32_t kTable = 0x08C01000;
    bomb2k5::open_everything(memory);  // nothing there yet
    memory.store32(0x0897EA8C, kHolder);
    memory.store32(kHolder + 0x2C, kTable);
    memory.store32(kTable + 8, 0x130E7FF9);  // _ARCADE_MEDIUM
    memory.store32(kTable + 16, 0x12345678);  // not _ARCADE_HARD
    bomb2k5::open_everything(memory);
    check(memory.load32(kTable + 12) == 0, "another object is left alone");
    memory.store32(kHolder + 0x20, 0x08986330);
    bomb2k5::open_everything(memory);
    check(memory.load32(kTable + 12) == 1 && memory.load32(kTable + 20) == 0 && memory.load32(kTable + 4) == 0, "a profile is opened, by name");

    // The frame rate: 60 only while the computer keeps up.
    using bomb2k5::RateMode;
    bomb2k5::RateGovernor governor;
    double pictures = 0;
    const auto play = [&](int vblanks, double busy_ms, double share = 1.0) {
        for (int i = 0; i < vblanks; ++i) {
            pictures += governor.rate() == 60 ? share : 0.5;
            governor.update(RateMode::kAutomatic, busy_ms, static_cast<std::uint64_t>(pictures));
        }
        return governor.rate();
    };
    check(play(600, 10.0) == 30, "a slow computer stays at 30");
    check(play(300, 3.0) == 60, "a fast one goes to 60");
    check(play(600, 9.0) == 60, "and stays there while there is time");
    check(play(60, 20.0) == 30, "it goes back to 30 when late");
    check(play(600, 3.0) == 30, "without trying again at once");
    bomb2k5::RateGovernor capped;
    for (int i = 0; i < 300; ++i) capped.update(RateMode::kAutomatic, 3.0, static_cast<std::uint64_t>(i));
    check(capped.rate() == 60, "a second governor goes to 60 too");
    for (int i = 0; i < 60; ++i) capped.update(RateMode::kAutomatic, bomb2k5::kFrameBudgetMs, 300 + static_cast<std::uint64_t>(i));
    check(capped.rate() == 30, "frames that use up their budget count as late");
    check(play(60 * 60, 3.0) == 60, "but it does try again later");
    check(play(600, 3.0, 0.2) == 60, "a scene that stands still is not a slow one");
    check(play(600, 3.0, 0.75) == 30, "45 pictures a second are worse than 30");
    bomb2k5::RateGovernor loading;
    int seen = 0;
    const auto run = [&](int vblanks, double busy_ms) {
        for (int i = 0; i < vblanks; ++i) loading.update(RateMode::kAutomatic, busy_ms, static_cast<std::uint64_t>(++seen));
        return loading.rate();
    };
    loading.enter("Menu");
    check(run(900, 3.0) == 60, "a menu at 60");
    loading.enter("");
    loading.enter("Robot");
    check(run(60, 20.0) == 30 && run(60 * 5, 3.0) == 60, "a puzzle that stumbles while it loads is soon back at 60");
    check(run(60 * 10, 3.0) == 60 && run(60, 20.0) == 30 && run(60 * 5, 3.0) == 30, "later it takes longer");
    loading.enter("Wires");
    check(run(60 * 5, 3.0) == 60, "until the next puzzle");
    check(governor.update(RateMode::k30, 1.0, 0) == 30, "the player's choice wins");
    memory.store32(0x0897E000, 30);
    bomb2k5::set_game_rate(memory, 60);
    check(memory.load32(0x0897E000) == 30, "unknown code keeps its rate");
    memory.store32(0x088817A8, 0x34040BB8);
    bomb2k5::set_game_rate(memory, 60);
    check(memory.load32(0x0897E000) == 60, "known code changes rate");
    return failures == 0 ? 0 : 1;
}
