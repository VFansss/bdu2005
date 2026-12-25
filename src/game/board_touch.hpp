#pragma once

#include "input_script.hpp"

#include "psprecomp/guest_memory.hpp"

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>

namespace bomb2k5 {

struct FingerStick {
    float x, y;
    float knob_x, knob_y;
};

/// Plays with a finger the puzzles where it chooses a piece, shows a place to go to, or takes the place of the
/// stick: Follow Sequence, Evasion, Balls, Train, Robot, Maze Chase, Mirrors, Pulleys, Matching Pairs, Moving Cups and Nodes. Used by DirectTouch, and like it
/// only presses buttons of the PSP; what is on the board is read from the game at every touch.
class BoardTouch {
public:
    /// `kind`: the first word of the puzzle.
    [[nodiscard]] static bool plays(std::uint32_t kind);
    /// Once per vblank. `touched`: the finger came down now.
    void apply(psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t puzzle, bool touched);
    /// No puzzle is on the screen.
    void leave(psprecomp::GuestMemory& memory);
    /// The robot follows its cards: only Triangle, which calls it back, does something.
    [[nodiscard]] bool robot_moves() const { return robot_moves_; }
    /// The stick that the finger is moving, to draw it: its middle and the knob, in pixels of 480x272.
    [[nodiscard]] std::optional<FingerStick> stick() const { return drawn_; }

private:
    struct Point {
        float x;
        float y;
    };
    struct Cell {
        int column;
        int row;
        bool operator==(const Cell&) const = default;
    };
    /// A button, pressed and released. The ones after it wait.
    struct Press {
        std::uint32_t button;
        /// Pressed again and again until this is true: for a third of a second after a direction the game ignores
        /// most buttons. When it takes too long, all that waits is forgotten. Without it, pressed once.
        std::function<bool()> done{};
        std::uint32_t piece = 0;  // a direction selects this one, and is held meanwhile
    };

    void follow_sequence(const psprecomp::GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched);
    void balls(psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t data, bool touched);
    void train(psprecomp::GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched);
    void pairs(psprecomp::GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched);
    void cups(psprecomp::GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched);
    void robot(psprecomp::GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched);
    void maze(const psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t data);
    void mirrors(psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t data, bool touched);
    void pulleys(psprecomp::GuestMemory& memory, Pad& pad, std::uint32_t data, bool touched);
    /// The next step of a piece on a board of 15 by 7 cells, from its place to `goal_`.
    void walk(const psprecomp::GuestMemory& memory, const Pad& pad, std::uint32_t board, Cell from);
    /// The stick moves around the place where the finger came down.
    void move_stick(Pad& pad, bool touched);
    /// Moves the cursor to a piece with a direction, until the number at `cursor` is `number`.
    void select(psprecomp::GuestMemory& memory, std::uint32_t cursor, std::uint32_t number, std::uint32_t piece);
    void press(psprecomp::GuestMemory& memory, Pad& pad);
    void forget(psprecomp::GuestMemory& memory);  // all that waits
    /// `nearest`: beside the board, the cell at its edge.
    [[nodiscard]] std::optional<Cell> cell_under(const psprecomp::GuestMemory& memory, const Pad& pad, int columns, int rows, bool nearest = false) const;
    /// The first step of the shortest way to `goal`, or to the nearest place that can be reached: 0 up, 1 left,
    /// 2 down, 3 right. Of two ways the one that begins with `ahead`.
    template <typename Free>
    static std::optional<int> way(int columns, int rows, const Free& free, Cell from, Cell goal, int ahead);

    std::uint32_t puzzle_ = 0;
    std::uint32_t kind_ = 0;
    std::deque<Press> presses_;
    int spent_ = 0;              // vblanks on the first one
    int rest_ = 0;               // vblanks before the next
    Point from_{};               // where the finger came down
    Point last_{};               // where it was last seen
    Point centre_{};             // of the stick
    std::optional<FingerStick> drawn_;
    int down_ = 0;               // vblanks since then
    bool moved_ = false;         // it is not a tap any more
    bool finger_ = false;        // in the previous vblank
    bool took_ = false;          // this touch took a ball, a card or a mirror
    bool charging_ = false;      // the finger is on a laser
    std::uint32_t taken_ = 0;    // the card
    std::optional<Cell> goal_;   // where the robot of the maze, the mirror or the gear goes
    Cell place_{};               // where that was at the last step
    int tries_ = 0;              // steps since then
    bool robot_moves_ = false;
};

}  // namespace bomb2k5
