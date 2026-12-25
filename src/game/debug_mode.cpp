#include "debug_mode.hpp"

#include <array>

namespace bomb2k5 {
namespace {

constexpr std::uint32_t kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80, kCircle = 0x2000, kCross = 0x4000;
constexpr std::array kCode{kUp, kUp, kDown, kDown, kLeft, kRight, kLeft, kRight, kCircle, kCross};
constexpr std::uint32_t kButtons = kUp | kRight | kDown | kLeft | kCircle | kCross;

// ULUS-10016. A streamed sound is an object of the game's heap that starts with the hash of its name.
constexpr std::uint32_t kMenuMusic = 0x4CE09CCE;
constexpr std::uint32_t kVoiceClass = 0x0898C188;  // at +0x14
constexpr std::uint32_t kPitch = 44100;            // at +0x68
constexpr std::uint32_t kState = 0x18;
constexpr std::uint32_t kPlaying = 2;
constexpr std::uint32_t kHeapStart = 0x08C00000;   // the object is made while starting: always near the beginning
constexpr std::uint32_t kHeapEnd = 0x08F00000;

bool is_menu_music(const psprecomp::GuestMemory& memory, std::uint32_t at) {
    return memory.load32(at) == kMenuMusic && memory.load32(at + 0x14) == kVoiceClass && memory.load32(at + 0x68) == kPitch;
}

}  // namespace

bool KonamiCode::feed(std::uint32_t buttons, bool in_menu) {
    const std::uint32_t pressed = buttons & ~before_ & kButtons;
    before_ = buttons;
    if (!in_menu) next_ = 0;
    if (!in_menu || pressed == 0) return false;
    if (pressed != kCode[next_]) {
        // A third "up" still leaves two of them behind.
        next_ = pressed != kUp ? 0 : next_ == 2 ? 2 : 1;
        return false;
    }
    if (++next_ < kCode.size()) return false;
    next_ = 0;
    return true;
}

bool MenuDetector::in_menu(const psprecomp::GuestMemory& memory) {
    if (music_ == 0 || !is_menu_music(memory, music_)) {
        music_ = 0;
        for (std::uint32_t at = kHeapStart; at < kHeapEnd && music_ == 0; at += 16)
            if (is_menu_music(memory, at)) music_ = at;
    }
    return music_ != 0 && memory.load32(music_ + kState) == kPlaying;
}

}  // namespace bomb2k5
