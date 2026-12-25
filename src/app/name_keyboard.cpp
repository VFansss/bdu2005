#include "name_keyboard.hpp"

#include "player_name.hpp"

#include "kernel.hpp"

#include <array>
#include <cctype>
#include <cstddef>
#include <string_view>
#include <utility>

namespace bomb2k5 {
namespace {

namespace button = pspweb::pad;

constexpr int kColumns = 10;
constexpr std::array<std::string_view, 4> kLetters{"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM.'!"};
constexpr int kLastRow = static_cast<int>(kLetters.size());

enum Special { kShift, kSpace, kErase, kDone };
struct Wide { std::string_view label; int first, last; };  // the columns under which it lies
constexpr std::array<Wide, 4> kWide{{{"Shift", 0, 1}, {"Space", 2, 5}, {"Delete", 6, 7}, {"Done", 8, 9}}};

constexpr float kLeft = 42, kTop = 86, kWidth = 36, kHeight = 26, kGap = 4;
constexpr int kRepeatAfter = 24, kRepeatEvery = 6;  // vblanks

constexpr std::size_t wide_at(int column) {
    std::size_t i = 0;
    while (column > kWide[i].last) ++i;
    return i;
}

}  // namespace

NameKeyboard::NameKeyboard(std::string text, std::size_t limit, Kind kind)
    : text_(std::move(text)), limit_(limit), kind_(kind), shift_(text_.empty() || kind == Kind::kCode) {}

void NameKeyboard::type(char letter) {
    if (!can_write(letter) || text_.size() >= limit_) return;
    text_ += kind_ == Kind::kCode ? static_cast<char>(std::toupper(static_cast<unsigned char>(letter))) : letter;
    if (kind_ != Kind::kCode) shift_ = false;
}

void NameKeyboard::erase() {
    if (!text_.empty()) text_.pop_back();
    if (text_.empty()) shift_ = true;
}

void NameKeyboard::move(int dx, int dy) {
    constexpr int kRows = kLastRow + 1;
    row_ = (row_ + dy + kRows) % kRows;
    if (dx == 0) return;
    if (row_ == kLastRow) {
        const Wide& here = kWide[wide_at(column_)];
        column_ = dx > 0 ? here.last : here.first;
    }
    column_ = (column_ + dx + kColumns) % kColumns;
}

void NameKeyboard::press(int row, int column) {
    row_ = row;
    column_ = column;
    if (row < kLastRow) {
        const char letter = kLetters[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
        type(shift_ ? letter : static_cast<char>(std::tolower(static_cast<unsigned char>(letter))));
        return;
    }
    switch (wide_at(column)) {
        case kShift: shift_ = !shift_ || kind_ == Kind::kCode; break;
        case kSpace: type(' '); break;
        case kErase: erase(); break;
        default: done(); break;
    }
}

void NameKeyboard::pick() { press(row_, column_); }

void NameKeyboard::update(const Pad& pad) {
    constexpr int kFar = 64;
    unsigned now = pad.buttons;
    if (pad.x < 128 - kFar) now |= button::kLeft;
    if (pad.x > 128 + kFar) now |= button::kRight;
    if (pad.y < 128 - kFar) now |= button::kUp;
    if (pad.y > 128 + kFar) now |= button::kDown;
    constexpr unsigned kDirections = button::kLeft | button::kRight | button::kUp | button::kDown;
    const unsigned pressed = now & ~before_;
    held_ = (now & kDirections) != 0 && (now & kDirections) == (before_ & kDirections) ? held_ + 1 : 0;
    const bool repeat = held_ >= kRepeatAfter && (held_ - kRepeatAfter) % kRepeatEvery == 0;
    before_ = now;

    const unsigned go = pressed | (repeat ? now & kDirections : 0);
    if ((go & button::kLeft) != 0) move(-1, 0);
    if ((go & button::kRight) != 0) move(1, 0);
    if ((go & button::kUp) != 0) move(0, -1);
    if ((go & button::kDown) != 0) move(0, 1);
    if ((pressed & button::kSquare) != 0) erase();
    if ((pressed & button::kTriangle) != 0) type(' ');
    if ((pressed & (button::kL | button::kR)) != 0) shift_ = !shift_ || kind_ == Kind::kCode;
    if ((pressed & button::kCross) != 0) pick();
    if ((pressed & button::kStart) != 0) done();
    if ((pressed & button::kCircle) != 0) cancel();

    if (pad.finger && !finger_before_) {
        const int row = static_cast<int>((pad.finger_y - kTop) / (kHeight + kGap));
        const int column = static_cast<int>((pad.finger_x - kLeft) / (kWidth + kGap));
        if (pad.finger_y >= kTop && row <= kLastRow && pad.finger_x >= kLeft && column < kColumns) press(row, column);
    }
    finger_before_ = pad.finger;
}

std::vector<NameKeyboard::Key> NameKeyboard::keys() const {
    std::vector<Key> keys;
    const auto x = [](int column) { return kLeft + static_cast<float>(column) * (kWidth + kGap); };
    const auto y = [](int row) { return kTop + static_cast<float>(row) * (kHeight + kGap); };
    for (int row = 0; row < kLastRow; ++row) {
        for (int column = 0; column < kColumns; ++column) {
            const char letter = kLetters[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
            const char shown = shift_ ? letter : static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
            keys.push_back({x(column), y(row), kWidth, kHeight, std::string(1, shown), row == row_ && column == column_, false});
        }
    }
    for (std::size_t i = 0; i < kWide.size(); ++i) {
        const Wide& wide = kWide[i];
        const float width = x(wide.last) + kWidth - x(wide.first);
        keys.push_back({x(wide.first), y(kLastRow), width, kHeight, std::string(wide.label),
                        row_ == kLastRow && wide_at(column_) == i, i == kShift && shift_});
    }
    return keys;
}

}  // namespace bomb2k5
