#pragma once

#include "input_script.hpp"

#include "psprecomp/guest_memory.hpp"

#include <cstdint>
#include <optional>

namespace bdu2k5 {

/// Plays some puzzles with a finger or the mouse on the picture itself: the mirror of Deflector follows it, a
/// tile of Wires turns and a cell of Detonator Lasers changes when touched. Everything else ignores it.
///
/// It becomes buttons of the PSP, so rules, speed and sounds stay the game's. Pieces and camera are read from
/// the game at every touch: later puzzles have many more pieces and a camera further away.
class DirectTouch {
public:
    /// Adds to `pad` what its finger means for the puzzle on screen. Once per vblank, before the game runs.
    void apply(psprecomp::GuestMemory& memory, Pad& pad);

private:
    void tap(psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle);
    static void drag(const psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle);

    struct Tap {
        float x;
        float y;
    };
    std::optional<Tap> waiting_;  // touched while the one before was still being pressed
    int left_ = 0;                // vblanks left of the buttons for the last touch
    std::uint32_t step_ = 0;      // the button that moves the cursor, before Cross
    int unseen_ = 1000;           // vblanks since the game last updated a puzzle
    std::uint32_t puzzle_ = 0;
    bool finger_ = false;         // in the previous vblank
};

}  // namespace bdu2k5
