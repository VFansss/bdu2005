#include "frame_rate.hpp"

#include <algorithm>
#include <cstdint>

namespace bomb2k5 {
namespace {

constexpr int kWindow = 120;             // two seconds of vblanks
constexpr double kSpareFor60Ms = 6.5;    // average work at 30 that leaves room for twice as much
constexpr int kTooManyLate = 12;         // in a window at 60
constexpr int kTooManyUneven = 2;        // windows in a row: one may be a loading screen
constexpr int kFirstRetry = 60 * 20;
constexpr int kSettling = 60 * 10;       // after something new appears
constexpr int kSettlingRetry = 60 * 2;

// Addresses of ULUS-10016.
constexpr std::uint32_t kRate = 0x0897E000;       // pictures per second, written once at start
constexpr std::uint32_t kStepCode = 0x088817A8;   // the function that computes 3000 / rate
constexpr std::uint32_t kStepWord = 0x34040BB8;   // ori a0, zero, 3000

}  // namespace

void RateGovernor::change(int rate) {
    rate_ = rate;
    frames_ = late_ = 0;
    busy_ = 0;
    first_ = pictures_;
}

void RateGovernor::enter(std::string_view place) {
    if (place == place_) return;
    place_ = place;
    if (place.empty()) return;
    settling_ = kSettling;
    failures_ = 0;
    wait_ = std::min(wait_, kSettlingRetry);
}

int RateGovernor::update(RateMode mode, double busy_ms, std::uint64_t pictures) {
    pictures_ = pictures;
    if (mode != RateMode::kAutomatic) {
        const int wanted = mode == RateMode::k60 ? 60 : 30;
        if (wanted != rate_) change(wanted);
        return rate_;
    }
    if (wait_ > 0) --wait_;
    if (settling_ > 0) --settling_;
    ++frames_;
    busy_ += busy_ms;
    if (busy_ms >= kFrameBudgetMs) ++late_;  // the work was cut short, or took longer than it may
    if (rate_ == 60 && frames_ >= kWindow) {
        // Between 30 and 60 pictures a second the movement is not smooth, whatever the reason: a browser may hold
        // the graphics back without any measured work taking long. Fewer than 30 are a scene that stands still.
        const std::uint64_t shown = pictures_ - first_;
        uneven_ = shown > kWindow * 0.55 && shown < kWindow * 0.93 ? uneven_ + 1 : 0;
    }
    if (rate_ == 60 && (late_ > kTooManyLate || uneven_ >= kTooManyUneven)) {
        uneven_ = 0;
        if (settling_ == 0) failures_ = std::min(failures_ + 1, 5);
        wait_ = settling_ > 0 ? kSettlingRetry : kFirstRetry << failures_;
        change(30);
    } else if (frames_ >= kWindow) {
        const bool spare = busy_ / frames_ < kSpareFor60Ms;
        change(rate_ == 30 && spare && wait_ == 0 ? 60 : rate_);
    }
    return rate_;
}

void set_game_rate(psprecomp::GuestMemory& memory, int rate) {
    const std::uint32_t now = memory.load32(kRate);
    if ((now != 30 && now != 60) || now == static_cast<std::uint32_t>(rate)) return;
    if (memory.load32(kStepCode) == kStepWord) memory.store32(kRate, static_cast<std::uint32_t>(rate));
}

}  // namespace bomb2k5
