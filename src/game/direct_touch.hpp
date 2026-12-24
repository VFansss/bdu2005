#pragma once

#include "input_script.hpp"

#include "psprecomp/guest_memory.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace bdu2k5 {

/// Plays some puzzles with a finger or the mouse on the picture itself: the mirror of Deflector follows it, a
/// tile of Wires turns and a cell of Detonator Lasers changes when touched, and its detectors go where the finger
/// is on their rail. Everything else ignores it.
///
/// It becomes buttons of the PSP, so rules, speed and sounds stay the game's. Pieces and camera are read from
/// the game at every touch: later puzzles have many more pieces and a camera further away.
class DirectTouch {
public:
    /// Adds to `pad` what its finger means for the puzzle on screen. Once per vblank, before the game runs.
    void apply(psprecomp::GuestMemory& memory, Pad& pad);
    /// The minigame being played, with a name of minigames.hpp. Empty in menus, scenes and pauses.
    [[nodiscard]] std::string_view minigame() const { return minigame_; }

private:
    void tap(psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle);
    bool find_detector(const psprecomp::GuestMemory& memory, const Pad& pad, std::uint32_t puzzle);
    void move_detector(const psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle);
    /// Presses `button` again and again. False when it has been tried for too long.
    bool repeat(Pad& pad, std::uint32_t button);
    static void drag(const psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle);

    struct Tap {
        float x;
        float y;
    };
    std::optional<Tap> waiting_;  // touched while the one before was still being pressed
    int left_ = 0;                // vblanks left of the buttons for the last touch
    std::uint32_t step_ = 0;      // the button that moves the cursor, before Cross
    std::uint32_t target_ = 0;    // the piece where the cursor must be for Cross
    int steps_ = 0;               // tried for this touch
    std::optional<std::uint32_t> detector_;  // the one that goes to `goal_`, in steps from the middle of its rail
    float goal_ = 0;
    float offset_ = 0;            // where it was in the previous vblank
    int tries_ = 0;               // vblanks spent without a result
    int rest_ = 0;                // vblanks without buttons before the next touch
    int unseen_ = 1000;           // vblanks since the game last updated a puzzle
    std::uint32_t puzzle_ = 0;
    std::string_view minigame_;
    bool finger_ = false;         // in the previous vblank
};

}  // namespace bdu2k5
