#pragma once

#include "input_script.hpp"

#include <string>
#include <vector>

namespace bomb2k5 {

/// The keyboard on the screen that asks for the name of a profile. It can be used with a gamepad alone, with the mouse
/// or a finger, or by typing. Only its behaviour and its places: Overlay draws it.
class NameKeyboard {
public:
    enum class State { kOpen, kDone, kCancelled };
    struct Key {
        float x, y, w, h;   // in pixels of 480x272
        std::string label;
        bool selected;
        bool on;            // Shift, while it is active
    };

    NameKeyboard(std::string text, std::size_t limit);

    /// The gamepad and the finger, once per frame. Holding a direction repeats it. What is held at the start is
    /// ignored until it is released.
    void update(const Pad& pad);
    void type(char letter);
    void erase();
    void move(int dx, int dy);
    void pick();
    void done() { state_ = State::kDone; }
    void cancel() { state_ = State::kCancelled; }

    [[nodiscard]] State state() const { return state_; }
    [[nodiscard]] const std::string& text() const { return text_; }
    [[nodiscard]] std::size_t limit() const { return limit_; }
    [[nodiscard]] std::vector<Key> keys() const;

private:
    void press(int row, int column);

    std::string text_;
    std::size_t limit_;
    State state_ = State::kOpen;
    int row_ = 1;
    int column_ = 0;
    bool shift_ = true;  // for one letter, as on phones
    unsigned before_ = ~0U;
    bool finger_before_ = true;
    int held_ = 0;       // frames in the same direction
};

}  // namespace bomb2k5
