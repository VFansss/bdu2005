#include "board_touch.hpp"

#include "minigames.hpp"
#include "piece_choice.hpp"
#include "puzzle_view.hpp"

#include "kernel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <vector>

namespace bomb2k5 {
namespace {

using psprecomp::GuestMemory;
namespace button = pspweb::pad;

constexpr std::uint32_t kMirrors = minigame_table(0);
constexpr std::uint32_t kBalls = minigame_table(1);
constexpr std::uint32_t kNodes = minigame_table(2);
constexpr std::uint32_t kRobot = minigame_table(3);
constexpr std::uint32_t kTrain = minigame_table(5);
constexpr std::uint32_t kSequence = minigame_table(7);
constexpr std::uint32_t kPulleys = minigame_table(8);
constexpr std::uint32_t kPairs = minigame_table(9);
constexpr std::uint32_t kCups = minigame_table(13);
constexpr std::uint32_t kEvasion = minigame_table(14);
constexpr std::uint32_t kMaze = minigame_table(17);
static_assert(minigame_name(kMirrors) == "Mirror" && minigame_name(kBalls) == "Ball" && minigame_name(kRobot) == "Robot");
static_assert(minigame_name(kTrain) == "Train" && minigame_name(kSequence) == "FollowSequence" && minigame_name(kPulleys) == "Pulley");
static_assert(minigame_name(kNodes) == "NodeGraph" && minigame_name(kPairs) == "MatchingPairs" && minigame_name(kCups) == "MovingCups");
static_assert(minigame_name(kEvasion) == "Connections" && minigame_name(kMaze) == "MazeChaseFollow");

constexpr std::uint32_t kData = 0x1230;  // what is different in each puzzle begins here; the numbers below count from it
constexpr std::uint32_t kNone = 0xFFFFFFFF;

// Follow Sequence: pointers to the lamps, eight bytes apart, and how many they are.
constexpr std::uint32_t kLampSize = 0x8, kLamps = 0x40;
constexpr std::array kLampButtons{button::kTriangle, button::kCircle, button::kCross, button::kSquare, button::kUp, button::kRight, button::kDown, button::kLeft};

// Balls: a camera that follows them, pointers to them, how many they are, the number of the selected one, and if
// the player moves it now.
constexpr std::uint32_t kBallCamera = kData;
constexpr std::uint32_t kBall = 0x30, kBallSize = 0x20, kBallCount = 0x28, kBallSelected = 0xE4, kBallTaken = 0xE8;

// Matching Pairs: the card under the cursor, the cards, each beginning with the pointer to its piece, and the
// number of the one that is face up.
constexpr std::uint32_t kPairSelected = 0x0, kPair = 0x4, kPairSize = 0x18, kPairCount = 0x304, kPairOpen = 0x630;

// Moving Cups: the cups two units apart, the cursor, and if the player may choose now.
constexpr std::uint32_t kCup = 0x0, kCupSize = 0xC, kCupCount = 0xC0, kCupColumn = 0xC4, kCupRow = 0xC8, kCupsReady = 0x160;
constexpr float kCupStep = 2;

// Train: the junctions, each beginning with the pointer to its piece, then its kind, its column and its row. How the
// rails lie is in the cell of the board.
constexpr std::uint32_t kJunctionCount = 0x4, kJunctionSelected = 0x8, kJunction = 0xC, kJunctionSize = 0x14;
constexpr std::uint32_t kJunctionColumn = 0x8, kJunctionRow = 0xC, kRails = 0x6E0, kRailColumns = 13;

// Robot: how many cards there are, the one taken, the one under the cursor (none: PLAY), and what is going on.
constexpr std::uint32_t kRobotMoves = 0x4, kCardCount = 0x10, kCardTaken = 0x8C, kCardSelected = 0x94, kCardsSwap = 0x98;
// Where they are drawn, always the same.
constexpr float kCardLeft = 15, kCardStep = 30, kCardTop = 236, kPlayRight = 48, kPlayTop = 200;

// Maze Chase: a byte for each cell, 0 when free, then the robot: its cell, where it looks, and the step it is making.
constexpr int kMazeColumns = 15, kMazeRows = 11;
constexpr std::uint32_t kRunner = 0xA8;
constexpr std::uint32_t kColumn = 0x4, kRow = 0x8, kFacing = 0xC, kMoving = 0x14, kStepX = 0x18, kStepY = 0x1C;
constexpr std::uint32_t kTurning = 0x20;  // -1 or 1 while it turns; kFacing changes only at the end
constexpr std::array kDirections{button::kUp, button::kLeft, button::kDown, button::kRight};  // in the order of kFacing
constexpr std::array<std::array<int, 2>, 4> kSteps{{{0, -1}, {-1, 0}, {0, 1}, {1, 0}}};

// Mirrors: the selected one, if it is being moved or turned, then all of them, with these inside: kind and pointer, column, row and turn.
constexpr std::uint32_t kMirrorSelected = 0x0, kMirrorTaken = 0x4, kMirror = 0x8, kMirrorSize = 0x34, kMirrorCount = 0x348;
constexpr std::uint32_t kMirrorColumn = 0x8, kMirrorRow = 0xC, kMirrorTurn = 0x10;
constexpr std::uint32_t kMovable = 1, kTurnable = 2;
// The lasers, a word for each cell of the board, and if they are shooting.
constexpr std::uint32_t kLaser = 0xFDC, kLaserSize = 0x18, kLaserCount = 0x103C, kShooting = 0x1040, kBoard = 0x1044;
constexpr int kBoardColumns = 15, kBoardRows = 7;

// Pulleys: how many gears there are, then each: pointer, column, row and a byte that is 1 when it can be moved. The first has the
// crank. Then the selected one, if it is taken, and the board.
constexpr std::uint32_t kGearCount = 0x5A4, kGear = 0xA4, kGearSize = 0x28, kGearColumn = 0x4, kGearRow = 0x8, kGearLoose = 0x14;
constexpr std::uint32_t kGearSelected = 0x5BC, kGearTaken = 0x5C0, kGearBoard = 0x5CC;
constexpr std::uint32_t kCrank = 0;

constexpr std::uint32_t kMost = 32;  // pieces of one kind: more than this is not a list

constexpr int kPress = 3;  // vblanks: the game reads the buttons every second one
constexpr int kRelease = 3;
constexpr int kPatience = 45;    // for one button
constexpr float kReach = 36;     // pixels from the middle of the stick to its edge
constexpr float kStill = 8;      // a finger that moves less than this is a tap
constexpr int kTapLength = 20;

/// The piece nearest to the finger, of `count` pointers `size` bytes apart, if it is less than `reach` units away.
struct Found {
    std::uint32_t number;
    float away;
};
std::optional<Found> piece_at(const GuestMemory& memory, const Camera& camera, const Pad& pad, std::uint32_t list, std::uint32_t size, std::uint32_t count, float reach) {
    std::optional<Found> found;
    if (count > kMost) return found;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t piece = memory.load32(list + i * size);
        if (!is_pointer(piece)) continue;
        const auto point = camera.see(load_vector(memory, piece + kPosition));
        if (!point) continue;
        const float away = std::hypot(point->x - pad.finger_x, point->y - pad.finger_y) / point->unit;
        if (away < (found ? found->away : reach)) found = Found{i, away};
    }
    return found;
}

/// True when the word at `address` is not any more what it was at the first question.
std::function<bool()> changes(const GuestMemory& memory, std::uint32_t address) {
    return [&memory, address, before = std::optional<std::uint32_t>()]() mutable {
        const std::uint32_t now = memory.load32(address);
        if (!before) before = now;
        return now != *before;
    };
}

int load_int(const GuestMemory& memory, std::uint32_t address) { return static_cast<int>(memory.load32(address)); }

}  // namespace

bool BoardTouch::plays(std::uint32_t kind) {
    return kind == kMirrors || kind == kBalls || kind == kRobot || kind == kTrain || kind == kSequence || kind == kEvasion || kind == kMaze ||
           kind == kNodes || kind == kPairs || kind == kCups || kind == kPulleys;
}

void BoardTouch::leave(GuestMemory& memory) {
    forget(memory);
    *this = {};
}

void BoardTouch::apply(GuestMemory& memory, Pad& pad, std::uint32_t puzzle, bool touched) {
    const std::uint32_t kind = memory.load32(puzzle);
    if (puzzle != puzzle_ || kind != kind_) leave(memory);
    puzzle_ = puzzle;
    kind_ = kind;
    if (touched) {
        from_ = {pad.finger_x, pad.finger_y};
        down_ = 0;
        moved_ = took_ = false;
    }
    if (pad.finger) {
        ++down_;
        last_ = {pad.finger_x, pad.finger_y};
        moved_ = moved_ || std::hypot(pad.finger_x - from_.x, pad.finger_y - from_.y) > kStill;
    }
    drawn_.reset();
    const std::uint32_t data = puzzle + kData;
    if (kind == kSequence) follow_sequence(memory, pad, data, touched);
    else if (kind == kEvasion) move_stick(pad, touched);
    else if (kind == kBalls) balls(memory, pad, data, touched);
    else if (kind == kTrain) train(memory, pad, data, touched);
    else if (kind == kPairs) pairs(memory, pad, data, touched);
    else if (kind == kCups) cups(memory, pad, data, touched);
    else if (kind == kNodes) {
        if (touched) presses_ = {{button::kCross}};  // it is all in the moment
    } else if (kind == kRobot) robot(memory, pad, data, touched);
    else if (kind == kMaze) maze(memory, pad, data);
    else if (kind == kPulleys) pulleys(memory, pad, data, touched);
    else mirrors(memory, pad, data, touched);
    press(memory, pad);
    finger_ = pad.finger;
}

void BoardTouch::forget(GuestMemory& memory) {
    if (!presses_.empty() && presses_.front().piece != 0) choose_piece(memory, 0);
    presses_.clear();
    spent_ = 0;
}

void BoardTouch::press(GuestMemory& memory, Pad& pad) {
    if (rest_ > 0) {  // the game must see that the button was released
        --rest_;
        return;
    }
    if (presses_.empty()) return;
    const Press& now = presses_.front();
    if (now.done ? now.done() : spent_ >= kPress) {
        if (now.piece != 0) choose_piece(memory, 0);
        presses_.pop_front();
        rest_ = spent_ > 0 ? kRelease - 1 : 0;
        spent_ = 0;
        return;
    }
    if (spent_ >= kPatience) {
        forget(memory);
        return;
    }
    if (now.piece != 0 && spent_ == 0) choose_piece(memory, now.piece);
    if (now.piece != 0 || spent_ % (kPress + kRelease) < kPress) pad.buttons |= now.button;
    ++spent_;
}

void BoardTouch::move_stick(Pad& pad, bool touched) {
    if (!pad.finger) return;
    if (touched) centre_ = from_;
    float x = pad.finger_x - centre_.x;
    float y = pad.finger_y - centre_.y;
    const float length = std::hypot(x, y);
    if (length > kReach) {  // the middle stays where the player saw it appear
        x *= kReach / length;
        y *= kReach / length;
    }
    pad.x = static_cast<std::uint8_t>(std::lround(128 + x / kReach * 127));
    pad.y = static_cast<std::uint8_t>(std::lround(128 + y / kReach * 127));
    drawn_ = FingerStick{centre_.x, centre_.y, centre_.x + x, centre_.y + y};
}

void BoardTouch::select(GuestMemory& memory, std::uint32_t cursor, std::uint32_t number, std::uint32_t piece) {
    presses_.push_back({button::kRight, [&memory, cursor, number] { return memory.load32(cursor) == number; }, piece});
}

void BoardTouch::follow_sequence(const GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched) {
    if (!touched) return;
    const auto lamp = piece_at(memory, Camera(memory, puzzle_), pad, data, kLampSize, memory.load32(data + kLamps), 1.3F);
    if (lamp && lamp->number < kLampButtons.size()) presses_.push_back({kLampButtons[lamp->number]});
}

void BoardTouch::balls(GuestMemory& memory, Pad& pad, std::uint32_t data, bool touched) {
    const auto taken = [&memory, data] { return memory.load8(data + kBallTaken) != 0; };
    if (taken()) {
        move_stick(pad, touched);
        // A tap puts the ball down, when it has slowed down. The one that took it does not.
        if (finger_ && !pad.finger && !moved_ && !took_ && down_ <= kTapLength) presses_.push_back({button::kCross, [taken] { return !taken(); }});
        return;
    }
    centre_ = from_;  // if the finger that takes the ball stays, the stick begins there
    const std::uint32_t count = memory.load32(data + kBallCount);
    const std::uint32_t selected = memory.load32(data + kBallSelected);
    const auto at = [&](std::uint32_t number) { return memory.load32(data + kBall + number * kBallSize); };
    if (touched) {
        const auto ball = piece_at(memory, Camera(memory, puzzle_, kBallCamera), pad, data + kBall, kBallSize, count, 1.2F);
        if (!ball) return;
        took_ = true;
        forget(memory);
        select(memory, data + kBallSelected, ball->number, at(ball->number));
        presses_.push_back({button::kCross, taken});
    } else if (took_ || !presses_.empty() || count > kMost) {
        return;
    } else if (pad.finger && moved_) {  // a stick beside the balls: for the selected one, which the camera follows
        took_ = true;
        presses_.push_back({button::kCross, taken});
    } else if (finger_ && !pad.finger && down_ <= kTapLength) {  // to the next one, which may be out of the picture
        for (std::uint32_t i = 1; i < count; ++i) {
            const std::uint32_t next = (selected + i) % count;
            if (!can_choose(memory, at(next))) continue;
            select(memory, data + kBallSelected, next, at(next));
            return;
        }
    }
}

void BoardTouch::train(GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched) {
    if (!touched) return;
    const auto junction = piece_at(memory, Camera(memory, puzzle_), pad, data + kJunction, kJunctionSize, memory.load32(data + kJunctionCount), 1.0F);
    if (!junction || presses_.size() >= 6) return;  // quick taps are done one after the other
    const std::uint32_t at = data + kJunction + junction->number * kJunctionSize;
    const std::uint32_t cell = memory.load32(at + kJunctionRow) * kRailColumns + memory.load32(at + kJunctionColumn);
    select(memory, data + kJunctionSelected, junction->number, memory.load32(at));
    presses_.push_back({button::kCross, changes(memory, data + kRails + cell * 4)});  // refused while the train is on it
}

void BoardTouch::pairs(GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched) {
    if (!touched) return;
    const auto card = piece_at(memory, Camera(memory, puzzle_), pad, data + kPair, kPairSize, memory.load32(data + kPairCount), 0.9F);
    if (!card || presses_.size() >= 4) return;
    select(memory, data + kPairSelected, card->number, memory.load32(data + kPair + card->number * kPairSize));
    presses_.push_back({button::kCross, changes(memory, data + kPairOpen)});
}

void BoardTouch::cups(GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched) {
    const std::uint32_t count = memory.load32(data + kCupCount);
    if (!touched || count > kMost || memory.load8(data + kCupsReady) == 0) return;
    // A cup is tall: its middle is half a unit above the board.
    const Camera camera(memory, puzzle_);
    std::optional<std::uint32_t> cup;
    float best = 1.2F;
    Vector first{1000, 0, 1000};
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t piece = memory.load32(data + kCup + i * kCupSize);
        if (!is_pointer(piece)) return;
        Vector place = load_vector(memory, piece + kPosition);
        first = {std::min(first[0], place[0]), 0, std::min(first[2], place[2])};
        place[1] += 0.5F;
        const auto point = camera.see(place);
        if (!point) continue;
        const float away = std::hypot(point->x - pad.finger_x, point->y - pad.finger_y) / point->unit;
        if (away < best) best = away, cup = piece;
    }
    if (!cup) return;
    forget(memory);
    const Vector place = load_vector(memory, *cup + kPosition);
    const auto go = [&](std::uint32_t cursor, float steps, std::uint32_t less, std::uint32_t more) {
        const auto wanted = static_cast<std::uint32_t>(std::lround(steps / kCupStep));
        const auto there = [&memory, cursor, wanted] { return memory.load32(cursor) == wanted; };
        presses_.push_back({memory.load32(cursor) > wanted ? less : more, there});
    };
    go(data + kCupColumn, place[0] - first[0], button::kLeft, button::kRight);
    go(data + kCupRow, place[2] - first[2], button::kUp, button::kDown);
    presses_.push_back({button::kCross, [&memory, data, piece = *cup] { return is_moving(memory, piece) || memory.load8(data + kCupsReady) == 0; }});
}

void BoardTouch::robot(GuestMemory& memory, const Pad& pad, std::uint32_t data, bool touched) {
    robot_moves_ = memory.load8(data + kRobotMoves) != 0;
    if (robot_moves_) {
        took_ = false;
        return;
    }
    if (memory.load8(data + kCardsSwap) != 0 || !presses_.empty()) return;
    const std::uint32_t count = memory.load32(data + kCardCount);
    const bool lifted = finger_ && !pad.finger;
    if ((!touched && !lifted) || count > kMost) return;
    const bool below = last_.y >= kCardTop;
    const auto choose = [&](std::uint32_t card) {
        memory.store32(data + kCardSelected, card);
        presses_.push_back({button::kCross});
    };
    if (touched && !below && last_.y >= kPlayTop && last_.x < kPlayRight) choose(kNone);
    const float place = std::floor((last_.x - kCardLeft) / kCardStep);
    if (!below || place < 0 || place >= static_cast<float>(count)) return;
    const auto card = static_cast<std::uint32_t>(place);
    if (touched) {
        took_ = memory.load32(data + kCardTaken) == kNone;
        taken_ = card;
    } else if (!took_ || card == taken_) {  // a card can also be dragged to its new place
        return;
    }
    choose(card);
}

std::optional<BoardTouch::Cell> BoardTouch::cell_under(const GuestMemory& memory, const Pad& pad, int columns, int rows, bool nearest) const {
    const auto place = Camera(memory, puzzle_).under(pad.finger_x, pad.finger_y);
    if (!place) return std::nullopt;
    float column = std::round((*place)[0]) + static_cast<float>(columns / 2);
    float row = std::round((*place)[2]) + static_cast<float>(rows / 2);
    if (nearest) column = std::clamp(column, 0.0F, static_cast<float>(columns - 1)), row = std::clamp(row, 0.0F, static_cast<float>(rows - 1));
    if (!(column >= 0 && row >= 0 && column < static_cast<float>(columns) && row < static_cast<float>(rows))) return std::nullopt;
    return Cell{static_cast<int>(column), static_cast<int>(row)};
}

template <typename Free>
std::optional<int> BoardTouch::way(int columns, int rows, const Free& free, Cell from, Cell goal, int ahead) {
    const auto inside = [&](Cell c) { return c.column >= 0 && c.row >= 0 && c.column < columns && c.row < rows; };
    const auto next = [](Cell c, int direction) { return Cell{c.column + kSteps[static_cast<std::size_t>(direction)][0], c.row + kSteps[static_cast<std::size_t>(direction)][1]}; };
    // How many steps every cell is away from one, -1 when it cannot be reached.
    const auto measure = [&](Cell start) {
        std::vector<int> away(static_cast<std::size_t>(columns * rows), -1);
        const auto at = [&](Cell c) -> int& { return away[static_cast<std::size_t>(c.row * columns + c.column)]; };
        std::deque<Cell> open{start};
        at(start) = 0;
        while (!open.empty()) {
            const Cell c = open.front();
            open.pop_front();
            for (int direction = 0; direction < 4; ++direction) {
                const Cell to = next(c, direction);
                if (!inside(to) || at(to) >= 0 || !(free(to.column, to.row) || to == from)) continue;
                at(to) = at(c) + 1;
                open.push_back(to);
            }
        }
        return away;
    };
    if (!inside(from) || !inside(goal)) return std::nullopt;
    const auto reached = measure(from);
    Cell best = from;
    const auto miss = [&](Cell c) { return (c.column - goal.column) * (c.column - goal.column) + (c.row - goal.row) * (c.row - goal.row); };
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
            if (const Cell c{column, row}; reached[static_cast<std::size_t>(row * columns + column)] >= 0 && miss(c) < miss(best)) best = c;
    if (best == from) return std::nullopt;
    const auto left = measure(best);
    const auto steps_from = [&](Cell c) { return left[static_cast<std::size_t>(c.row * columns + c.column)]; };
    std::optional<int> first;
    for (int direction = 0; direction < 4; ++direction) {
        const Cell to = next(from, direction);
        if (inside(to) && steps_from(to) >= 0 && steps_from(to) == steps_from(from) - 1 && (!first || direction == ahead)) first = direction;
    }
    return first;
}

void BoardTouch::maze(const GuestMemory& memory, Pad& pad, std::uint32_t data) {
    if (pad.finger)
        if (const auto cell = cell_under(memory, pad, kMazeColumns, kMazeRows, true)) goal_ = cell;
    if (!goal_) return;
    const std::uint32_t runner = data + kRunner;
    Cell from{load_int(memory, runner + kColumn), load_int(memory, runner + kRow)};
    if (load_float(memory, runner + kMoving) > 0) {  // the next choice is at the end of this step
        from.column += load_int(memory, runner + kStepX);
        from.row += load_int(memory, runner + kStepY);
    }
    const auto free = [&](int column, int row) { return memory.load8(data + static_cast<std::uint32_t>(row * kMazeColumns + column)) == 0; };
    // Of two ways of the same length, the one where it will look when it has turned. Any other choice turns it back, for ever.
    const int ahead = (load_int(memory, runner + kFacing) + load_int(memory, runner + kTurning)) & 3;
    const auto direction = way(kMazeColumns, kMazeRows, free, from, *goal_, ahead);
    if (direction) pad.buttons |= kDirections[static_cast<std::size_t>(*direction)];
    else if (!pad.finger) goal_.reset();
}

void BoardTouch::mirrors(GuestMemory& memory, Pad& pad, std::uint32_t data, bool touched) {
    const std::uint32_t selected = memory.load32(data + kMirrorSelected);
    const std::uint32_t count = memory.load32(data + kMirrorCount);
    if (selected >= std::min(count, kMost) || count > kMost) return;
    const auto is_taken = [&memory, data] { return memory.load8(data + kMirrorTaken) != 0; };
    const bool taken = is_taken();
    const auto at = [&](std::uint32_t number) { return data + kMirror + number * kMirrorSize; };
    if (memory.load8(data + kShooting) != 0) goal_.reset();
    if (touched) {
        const Camera camera(memory, puzzle_);
        const auto laser = piece_at(memory, camera, pad, data + kLaser, kLaserSize, memory.load32(data + kLaserCount), 1.1F);
        const auto mirror = piece_at(memory, camera, pad, data + kMirror + 4, kMirrorSize, count, 0.8F);
        goal_.reset();
        if (laser && (!mirror || laser->away < mirror->away)) {
            charging_ = true;
            forget(memory);
        } else if (mirror) {
            const std::uint32_t kind = memory.load32(at(mirror->number));
            if (kind != kMovable && kind != kTurnable) return;
            took_ = kind == kMovable;
            const std::uint32_t piece = at(mirror->number);
            forget(memory);
            if (mirror->number != selected) {
                presses_.push_back({button::kCross, [is_taken] { return !is_taken(); }});
                presses_.push_back({button::kRight, [&memory, data, mirror] { return memory.load32(data + kMirrorSelected) == mirror->number; }, memory.load32(piece + 4)});
            }
            presses_.push_back({button::kCross, is_taken});
            if (kind == kTurnable)
                presses_.push_back({button::kRight, [&memory, piece, before = memory.load32(piece + kMirrorTurn)] { return memory.load32(piece + kMirrorTurn) != before; }});
        } else if (taken) {
            goal_ = cell_under(memory, pad, kBoardColumns, kBoardRows);
        }
        tries_ = 0;
    }
    if (!pad.finger) charging_ = false;
    if (charging_) pad.buttons |= button::kCircle;
    if (pad.finger && took_ && moved_) {
        const auto cell = cell_under(memory, pad, kBoardColumns, kBoardRows);
        if (cell && cell != goal_) goal_ = cell, tries_ = 0;
    }
    if (!taken || memory.load32(at(selected)) != kMovable) goal_.reset();
    walk(memory, pad, data + kBoard, {load_int(memory, at(selected) + kMirrorColumn), load_int(memory, at(selected) + kMirrorRow)});
}

void BoardTouch::walk(const GuestMemory& memory, const Pad& pad, std::uint32_t board, Cell from) {
    constexpr int kMostTries = 12;  // presses that move nothing
    if (!goal_ || !presses_.empty()) return;
    if (from != place_) place_ = from, tries_ = 0;
    const auto free = [&](int column, int row) {
        const std::uint32_t cell = memory.load32(board + static_cast<std::uint32_t>(row * kBoardColumns + column) * 4);
        return cell == 0 || cell == 6;  // 6 holds a bonus
    };
    const auto direction = way(kBoardColumns, kBoardRows, free, from, *goal_, -1);
    if (direction && ++tries_ <= kMostTries) presses_.push_back({kDirections[static_cast<std::size_t>(*direction)]});
    else if (!direction && !pad.finger) goal_.reset();
}

void BoardTouch::pulleys(GuestMemory& memory, Pad& pad, std::uint32_t data, bool touched) {
    const std::uint32_t selected = memory.load32(data + kGearSelected);
    const std::uint32_t count = memory.load32(data + kGearCount);
    if (selected >= count || count > kMost) return;
    const auto is_taken = [&memory, data] { return memory.load8(data + kGearTaken) != 0; };
    const bool taken = is_taken();
    const bool cranking = taken && selected == kCrank;
    const auto at = [&](std::uint32_t number) { return data + kGear + number * kGearSize; };
    // With the crank in hand the whole picture is a stick, and only a tap can be for a gear.
    if (cranking) move_stick(pad, touched);
    const bool tapped = finger_ && !pad.finger && !moved_ && !took_ && down_ <= kTapLength;
    if (cranking ? tapped : touched) {
        Pad finger = pad;
        finger.finger_x = last_.x;
        finger.finger_y = last_.y;
        const auto gear = piece_at(memory, Camera(memory, puzzle_), finger, data + kGear, kGearSize, count, 0.9F);
        goal_.reset();
        if (gear && (gear->number == kCrank || memory.load8(at(gear->number) + kGearLoose) == 1)) {
            took_ = true;
            centre_ = from_;  // if this finger stays on the crank, the stick begins there
            if (gear->number != selected || !taken) {
                forget(memory);
                if (taken) presses_.push_back({button::kCross, [is_taken] { return !is_taken(); }});
                if (gear->number != selected) select(memory, data + kGearSelected, gear->number, memory.load32(at(gear->number)));
                presses_.push_back({button::kCross, is_taken});
            }
        } else if (!cranking && (!gear || selected == kCrank)) {
            // Arrows go round the selected gear before it is taken, and round the crank from the start: for the player it is
            // already in hand.
            if (!taken) {
                forget(memory);
                presses_.push_back({button::kCross, is_taken});
            }
            took_ = selected == kCrank;
            centre_ = from_;
            if (selected != kCrank) goal_ = cell_under(memory, pad, kBoardColumns, kBoardRows);
        }
        tries_ = 0;
    }
    if (selected == kCrank) return;
    if (pad.finger && took_ && moved_ && presses_.empty()) {  // it can also be dragged
        const auto cell = cell_under(memory, pad, kBoardColumns, kBoardRows);
        if (cell && cell != goal_) goal_ = cell, tries_ = 0;
    }
    if (!taken && presses_.empty()) goal_.reset();
    walk(memory, pad, data + kGearBoard, {load_int(memory, at(selected) + kGearColumn), load_int(memory, at(selected) + kGearRow)});
}

}  // namespace bomb2k5
