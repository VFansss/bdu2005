#pragma once

#include "psprecomp/guest_memory.hpp"

#include <cstdint>
#include <string_view>

namespace bomb2k5 {

/// The time the game may work for one vblank. What is left of the 16.7 ms goes to the picture and the sound; a scene
/// that loads continues in the next vblank, and the threads of the sound get their turn in between.
constexpr double kFrameBudgetMs = 14.0;

enum class RateMode { kAutomatic, k30, k60 };

/// Chooses between 60 pictures a second and the 30 of the PSP. A steady 30 looks better than a 60 that
/// stumbles, so automatic mode goes back to 30 as soon as the computer cannot keep up.
class RateGovernor {
public:
    /// Call once per vblank with the time its work took and the number of pictures the game has shown since it
    /// started. Returns the rate to use from now on.
    int update(RateMode mode, double busy_ms, std::uint64_t pictures);
    /// The minigame or place on the screen, "" while loading. Something new stumbles while it loads and while its
    /// code is translated, which says nothing about the computer: for some seconds 60 is given up, but tried again soon.
    void enter(std::string_view place);
    [[nodiscard]] int rate() const { return rate_; }

private:
    void change(int rate);

    int rate_ = 30;
    int frames_ = 0;       // in the current window
    int late_ = 0;         // of those, without time to spare
    double busy_ = 0;
    std::uint64_t pictures_ = 0;    // the last count received
    std::uint64_t first_ = 0;       // and the one at the start of the window
    int uneven_ = 0;                // windows in a row at 60 with pictures missing
    int wait_ = 0;         // vblanks before 60 may be tried again
    int failures_ = 0;
    int settling_ = 0;     // vblanks left in which a failure does not count
    std::string_view place_;
};

/// Smart Bomb's engine advances in steps of 3000 / rate ticks, and its logic follows the clock: writing 60
/// over its 30 doubles the pictures without speeding up the game. Does nothing until the engine has
/// started, or if the code in memory is not the one expected.
void set_game_rate(psprecomp::GuestMemory& memory, int rate);

}  // namespace bomb2k5
