#pragma once

#include "board_touch.hpp"
#include "input_script.hpp"
#include "menu_touch.hpp"

#include "psprecomp/guest_memory.hpp"
#include "kernel.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace bomb2k5 {

/// Plays some puzzles with a finger or the mouse on the picture itself: the mirror of Deflector follows it, a
/// tile of Wires turns (the other way after a long touch) and a cell of Detonator Lasers changes when touched, and its detectors go where the finger
/// is on their rail. The rod in front of the detonator is pulled out by holding a finger on it, and they are turned with
/// a swipe or a tap beside them. The other puzzles are in BoardTouch, menus and the choice of a module are in MenuTouch. Everything else ignores it.
///
/// It becomes buttons of the PSP, so rules, speed and sounds stay the game's. Pieces and camera are read from
/// the game at every touch: later puzzles have many more pieces and a camera further away.
class DirectTouch {
public:
    /// Adds to `pad` what its finger means for the puzzle on screen. Once per vblank, before the game runs.
    void apply(psprecomp::GuestMemory& memory, Pad& pad);
    /// The minigame being played, with a name of minigames.hpp, "RobotMoving", or a place of MenuTouch::name.
    [[nodiscard]] std::string_view minigame() const { return minigame_; }
    /// The stick under the finger, for who draws the buttons.
    [[nodiscard]] std::optional<FingerStick> stick() const { return stick_; }

private:
    void tap(psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle);
    bool find_detector(const psprecomp::GuestMemory& memory, const Pad& pad, std::uint32_t puzzle);
    void move_detector(const psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle);
    /// Presses `button` again and again. False when it has been tried for too long.
    bool repeat(Pad& pad, std::uint32_t button);
    void pull(const psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle, bool touched);
    static void drag(const psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle);

    struct Tap {
        float x;
        float y;
        std::uint32_t button = pspweb::pad::kCross;
    };
    MenuTouch elsewhere_;
    BoardTouch boards_;
    std::optional<FingerStick> stick_;
    std::optional<Tap> pressed_;  // on a tile of Wires, by a finger that is still down
    int long_ = 0;                // vblanks since then
    std::uint32_t button_ = 0;    // for the piece under the cursor
    std::optional<Tap> waiting_;  // touched while the one before was still being pressed
    int left_ = 0;                // vblanks left of the buttons for the last touch
    std::uint32_t step_ = 0;      // the button that moves the cursor, before Cross
    std::uint32_t target_ = 0;    // the piece where the cursor must be for Cross
    int steps_ = 0;               // tried for this touch
    std::optional<std::uint32_t> detector_;  // the one that goes to `goal_`, in steps from the middle of its rail
    float goal_ = 0;
    float offset_ = 0;            // where it was in the previous vblank
    Tap from_{};                  // where the finger came down, or the last turn of the rods began
    enum class Hand { kFree, kPulling, kTurning } hand_ = Hand::kFree;  // on the rods
    bool held_ = false;           // the finger came down on the rods
    int waited_ = 0;              // vblanks since then
    Tap last_{};                  // where the finger was
    std::uint32_t pulled_rod_ = 0;
    int tries_ = 0;               // vblanks spent without a result
    int rest_ = 0;                // vblanks without buttons before the next touch
    int unseen_ = 1000;           // vblanks since the game last updated a puzzle
    std::uint32_t puzzle_ = 0;
    std::string_view minigame_;
    bool finger_ = false;         // in the previous vblank
};

}  // namespace bomb2k5
