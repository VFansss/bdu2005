#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bomb2k5 {

/// What the PSP pad says: SceCtrl button bits and the stick, 128 = centre.
struct Pad {
    std::uint32_t buttons = 0;
    std::uint8_t x = 128;
    std::uint8_t y = 128;
    // A finger or the mouse on the picture, in pixels of 480x272. See direct_touch.hpp.
    bool finger = false;
    float finger_x = 0;
    float finger_y = 0;
};

/// Input written beforehand, for tests: each entry holds for `length` frames.
class InputScript {
public:
    /// "frame:hex:length" for buttons, "frame:x,y:length" for the stick. False when it is neither.
    bool add(const std::string& text) {
        const auto a = text.find(':');
        const auto b = text.rfind(':');
        if (a == std::string::npos || a == b) return false;
        const std::string value = text.substr(a + 1, b - a - 1);
        const auto comma = value.find(',');
        try {
            Entry e{std::stoi(text.substr(0, a)), std::stoi(text.substr(b + 1)), {}, comma != std::string::npos};
            if (e.stick) {
                e.pad.x = static_cast<std::uint8_t>(std::stoi(value.substr(0, comma)));
                e.pad.y = static_cast<std::uint8_t>(std::stoi(value.substr(comma + 1)));
            } else {
                e.pad.buttons = static_cast<std::uint32_t>(std::stoul(value, nullptr, 16));
            }
            entries_.push_back(e);
        } catch (const std::exception&) {
            return false;
        }
        return true;
    }

    [[nodiscard]] Pad at(int frame) const {
        Pad pad;
        for (const auto& e : entries_) {
            if (frame < e.frame || frame >= e.frame + e.length) continue;
            pad.buttons |= e.pad.buttons;
            if (e.stick) pad.x = e.pad.x, pad.y = e.pad.y;
        }
        return pad;
    }

private:
    struct Entry {
        int frame;
        int length;
        Pad pad;
        bool stick;
    };
    std::vector<Entry> entries_;
};

}  // namespace bomb2k5
