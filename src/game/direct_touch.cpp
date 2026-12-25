#include "direct_touch.hpp"

#include "cheats.hpp"
#include "minigames.hpp"

#include "kernel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

namespace bomb2k5 {
namespace {

using psprecomp::GuestMemory;
using Vector = std::array<float, 3>;

// Where the puzzle begins in its module, and the first word there for the puzzles played here.
constexpr std::uint32_t kPuzzle = 0x20;
constexpr std::uint32_t kWires = minigame_table(4);
constexpr std::uint32_t kRods = minigame_table(6);
constexpr std::uint32_t kDeflector = minigame_table(12);
constexpr std::uint32_t kLasers = minigame_table(18);
static_assert(minigame_name(kWires) == "Wires" && minigame_name(kRods) == "DetonatorRods" && minigame_name(kDeflector) == "Deflections" && minigame_name(kLasers) == "Hex");

// In every puzzle: where the camera stands, and its rotation as a quaternion, both seen from the puzzle.
constexpr std::uint32_t kCamera = 0x580;
constexpr std::uint32_t kCameraTurn = 0x590;
// In every piece: its position in the puzzle.
constexpr std::uint32_t kPosition = 0x30;

// The mirror that the player moves.
constexpr std::uint32_t kMirror = 0x14BC;
constexpr std::uint32_t kMirrorSpeed = 0x14C8;

// The number of the piece under the cursor.
constexpr std::uint32_t kWiresCursor = 0x1230;
constexpr std::uint32_t kLasersCursor = 0x135C;
// The tiles of Wires, each beginning with the pointer to its piece. The list ends where pointers end.
constexpr std::uint32_t kTiles = 0x1234;
constexpr std::uint32_t kTileSize = 0x20;
constexpr std::uint32_t kMostTiles = 128;  // 15 at the beginning, 65 seen later

// Detonator Lasers: the detectors at the top, on the left and on the right, and the number of the selected one.
constexpr std::uint32_t kDetectors = 0x13B0;
constexpr std::uint32_t kSelected = 0x1360;
constexpr std::uint32_t kNothing = 0xFFFFFFFF;
// In a detector: the step it is going to, and how far it is from the middle of its rail.
constexpr std::uint32_t kDetectorStep = 0x26C;
constexpr std::uint32_t kDetectorOffset = 0x6D4;
constexpr float kStepLength = 0.75F;
constexpr float kLastStep = 2;  // on both sides

// Detonator Rods: the list of the rods, how many they are and the number of the one in front.
constexpr std::uint32_t kRodList = 0x1230;
constexpr std::uint32_t kRodSize = 0x1C;
constexpr std::uint32_t kRodCount = 0x14E4;
constexpr std::uint32_t kRodInFront = 0x14E8;
constexpr std::uint32_t kMostRods = 24;
// In a rod: how far it is out, from -4.5 to 0, and 0 when it is done, 1 for a good one, 2 for a red one.
constexpr std::uint32_t kRodPull = 0x4;
constexpr std::uint32_t kRodState = 0xC;
// On the screen. The camera comes closer during a pull, so the finger counts from where it came down.
constexpr float kPullPixels = 15;  // for one unit: 68 pixels for a whole rod
constexpr float kPullStart = 8, kTurnStart = 45;
constexpr float kFrontLeft = 165, kFrontRight = 315, kScreenEnd = 262;
constexpr int kTurnPress = 4;

constexpr int kPress = 3;  // vblanks: the game reads the buttons every second one
constexpr int kRelease = 3;
constexpr int kStep = kPress + kRelease;

bool is_pointer(std::uint32_t value) { return value >= 0x08800000 && value < 0x09FFF000 && value % 4 == 0; }

float load_float(const GuestMemory& memory, std::uint32_t address) {
    float value = 0;
    const std::uint32_t bits = memory.load32(address);
    static_assert(sizeof value == sizeof bits);
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

Vector load_vector(const GuestMemory& memory, std::uint32_t address) {
    return {load_float(memory, address), load_float(memory, address + 4), load_float(memory, address + 8)};
}

float dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/// Turns a position in the puzzle into a point of the 480x272 picture. The camera looks along its +z, with +x to the left.
class Camera {
public:
    Camera(const GuestMemory& memory, std::uint32_t puzzle) : place_(load_vector(memory, puzzle + kCamera)) {
        const Vector v = load_vector(memory, puzzle + kCameraTurn);
        const float w = load_float(memory, puzzle + kCameraTurn + 12);
        const auto turn = [&](const Vector& p) {
            const Vector t{2 * (v[1] * p[2] - v[2] * p[1]), 2 * (v[2] * p[0] - v[0] * p[2]), 2 * (v[0] * p[1] - v[1] * p[0])};
            return Vector{p[0] + w * t[0] + v[1] * t[2] - v[2] * t[1], p[1] + w * t[1] + v[2] * t[0] - v[0] * t[2],
                          p[2] + w * t[2] + v[0] * t[1] - v[1] * t[0]};
        };
        left_ = turn({1, 0, 0});
        up_ = turn({0, 1, 0});
        ahead_ = turn({0, 0, 1});
    }

    struct Point {
        float x, y;
        float unit;  // pixels of one unit of the puzzle there
    };
    [[nodiscard]] std::optional<Point> see(const Vector& position) const {
        const Vector from{position[0] - place_[0], position[1] - place_[1], position[2] - place_[2]};
        const float distance = dot(ahead_, from);
        if (!(distance > 0.1F)) return std::nullopt;  // also when it is not a number
        const float unit = kLens / distance;
        return Point{240 - unit * dot(left_, from), 136 - unit * dot(up_, from), unit};
    }

private:
    static constexpr float kLens = 328.33F;  // 136 / tan(22.5 degrees): every puzzle has the same lens

    Vector place_;
    Vector left_{};
    Vector up_{};
    Vector ahead_{};
};

/// Where the pieces with a cursor are, in the order of their numbers.
std::vector<Vector> find_pieces(const GuestMemory& memory, std::uint32_t puzzle) {
    std::vector<Vector> pieces;
    if (memory.load32(puzzle) == kWires) {
        for (std::uint32_t i = 0; i < kMostTiles; ++i) {
            const std::uint32_t piece = memory.load32(puzzle + kTiles + i * kTileSize);
            if (!is_pointer(piece)) break;
            pieces.push_back(load_vector(memory, piece + kPosition));
        }
    } else {  // Detonator Lasers: always the same 19 cells, in columns
        constexpr std::array kColumns{3, 4, 5, 4, 3};
        for (int column = 0; column < 5; ++column)
            for (int row = 0; row < kColumns[static_cast<std::size_t>(column)]; ++row)
                pieces.push_back({0.75F * static_cast<float>(column - 2), 0,
                                  0.866F * (static_cast<float>(row) - static_cast<float>(kColumns[static_cast<std::size_t>(column)] - 1) / 2)});
    }
    return pieces;
}

std::optional<std::size_t> piece_at(const Camera& camera, const std::vector<Vector>& pieces, float x, float y) {
    std::optional<std::size_t> touched;
    float best = 0.6F;  // pieces are about one unit apart: further than this is outside the board
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const auto point = camera.see(pieces[i]);
        if (!point) continue;
        const float away = std::hypot(point->x - x, point->y - y) / point->unit;
        if (away < best) best = away, touched = i;
    }
    return touched;
}

/// The rail of a detector: its middle is `kPosition`, and it goes around the board at a right angle to it.
struct Rail {
    Vector middle{};
    Vector along{};  // one unit towards the higher steps

    static std::optional<Rail> of(const GuestMemory& memory, std::uint32_t puzzle, std::uint32_t detector) {
        const std::uint32_t piece = memory.load32(puzzle + kDetectors + detector * 4);
        if (!is_pointer(piece)) return std::nullopt;
        Rail rail;
        rail.middle = load_vector(memory, piece + kPosition);
        const float radius = std::hypot(rail.middle[0], rail.middle[2]);
        if (!(radius > 0.1F)) return std::nullopt;
        rail.along = {-rail.middle[2] / radius, 0, rail.middle[0] / radius};
        return rail;
    }
    [[nodiscard]] Vector at(float step) const {
        return {middle[0] + along[0] * step * kStepLength, 0, middle[2] + along[2] * step * kStepLength};
    }
    /// The direction that moves the detector to higher steps, or to lower ones.
    [[nodiscard]] std::uint32_t button(bool higher) const {
        const float x = higher ? along[0] : -along[0];
        const float z = higher ? along[2] : -along[2];
        if (std::abs(x) > std::abs(z)) return x > 0 ? pspweb::pad::kRight : pspweb::pad::kLeft;
        return z > 0 ? pspweb::pad::kDown : pspweb::pad::kUp;
    }
    /// The direction from the detector to the cells.
    [[nodiscard]] std::uint32_t inwards() const {
        if (std::abs(middle[0]) > std::abs(middle[2])) return middle[0] > 0 ? pspweb::pad::kLeft : pspweb::pad::kRight;
        return middle[2] > 0 ? pspweb::pad::kUp : pspweb::pad::kDown;
    }
    struct Nearest {
        float step;
        float away;  // in units of the puzzle
    };
    [[nodiscard]] Nearest nearest(const Camera& camera, float x, float y) const {
        Nearest best{0, 1000};
        for (float step = -kLastStep; step <= kLastStep; ++step) {
            const auto point = camera.see(at(step));
            if (!point) continue;
            const float away = std::hypot(point->x - x, point->y - y) / point->unit;
            if (away < best.away) best = {step, away};
        }
        return best;
    }
};

}  // namespace

void DirectTouch::apply(GuestMemory& memory, Pad& pad) {
    const std::uint32_t module = take_module(memory);
    if (module != 0) {
        puzzle_ = module + kPuzzle;
        unseen_ = 0;
    } else if (unseen_ < 1000) {
        ++unseen_;
    }
    const bool touched = pad.finger && !finger_;
    finger_ = pad.finger;
    if (unseen_ > 6 || !is_pointer(puzzle_)) {  // no puzzle: it is updated every second vblank
        waiting_.reset();
        detector_.reset();
        held_ = false;
        left_ = 0;
        elsewhere_.apply(memory, pad);
        minigame_ = elsewhere_.name();
        return;
    }
    elsewhere_.leave();
    const std::uint32_t kind = memory.load32(puzzle_);
    minigame_ = minigame_name(kind);
    if (touched) {
        detector_.reset();
        tries_ = 0;
        if (kind == kWires || (kind == kLasers && !find_detector(memory, pad, puzzle_))) waiting_ = Tap{pad.finger_x, pad.finger_y};
    }
    if (kind == kRods) pull(memory, pad, puzzle_, touched);
    else if (kind == kDeflector) drag(memory, pad, puzzle_);
    else if (detector_ && left_ == 0) move_detector(memory, pad, puzzle_);
    else tap(memory, pad, puzzle_);
}

bool DirectTouch::repeat(Pad& pad, std::uint32_t button) {
    constexpr int kPeriod = 8;
    if (tries_ >= 10 * kPeriod) return false;
    if (tries_++ % kPeriod < kPeriod / 2) pad.buttons |= button;
    return true;
}

bool DirectTouch::find_detector(const GuestMemory& memory, const Pad& pad, std::uint32_t puzzle) {
    const Camera camera(memory, puzzle);
    float best = 1;  // further than this is not beside a rail
    for (const Vector& cell : find_pieces(memory, puzzle))
        if (const auto point = camera.see(cell)) best = std::min(best, std::hypot(point->x - pad.finger_x, point->y - pad.finger_y) / point->unit);
    for (std::uint32_t i = 0; i < 3; ++i) {
        const auto rail = Rail::of(memory, puzzle, i);
        if (!rail) continue;
        const auto place = rail->nearest(camera, pad.finger_x, pad.finger_y);
        if (place.away >= best) continue;
        best = place.away;
        detector_ = i;
        goal_ = place.step;
        waiting_.reset();
    }
    return detector_.has_value();
}

void DirectTouch::move_detector(const GuestMemory& memory, Pad& pad, std::uint32_t puzzle) {
    const auto rail = Rail::of(memory, puzzle, *detector_);
    if (!rail) {
        detector_.reset();
        return;
    }
    if (pad.finger) goal_ = rail->nearest(Camera(memory, puzzle), pad.finger_x, pad.finger_y).step;
    if (memory.load32(puzzle + kSelected) != *detector_) {
        if (!repeat(pad, pspweb::pad::kL)) detector_.reset();
        return;
    }
    const std::uint32_t piece = memory.load32(puzzle + kDetectors + *detector_ * 4);
    const float ahead = goal_ - load_float(memory, piece + kDetectorStep);
    if (std::abs(ahead) < 0.5F) {  // there, or on the last step
        tries_ = 0;
        if (!pad.finger) detector_.reset();
        return;
    }
    const float offset = load_float(memory, piece + kDetectorOffset);
    tries_ = offset == offset_ ? tries_ + 1 : 0;
    offset_ = offset;
    if (tries_ > 60) detector_.reset();  // something stops it
    else pad.buttons |= rail->button(ahead > 0);
}

void DirectTouch::tap(GuestMemory& memory, Pad& pad, std::uint32_t puzzle) {
    if (left_ == 0 && waiting_) {
        const std::uint32_t kind = memory.load32(puzzle);
        const auto pieces = find_pieces(memory, puzzle);
        const auto touched = piece_at(Camera(memory, puzzle), pieces, waiting_->x, waiting_->y);
        if (!touched) {
            waiting_.reset();
            return;
        }
        if (kind == kLasers) {
            const std::uint32_t selected = memory.load32(puzzle + kSelected);  // a detector: first back to the cells
            const auto rail = selected != kNothing ? Rail::of(memory, puzzle, selected) : std::nullopt;
            if (rail) {
                rest_ = kRelease + 1;
                if (!repeat(pad, rail->inwards())) waiting_.reset();
                return;
            }
        }
        if (rest_ > 0) {  // the game must see that the button was released
            --rest_;
            return;
        }
        waiting_.reset();
        const std::uint32_t cursor = puzzle + (kind == kWires ? kWiresCursor : kLasersCursor);
        target_ = static_cast<std::uint32_t>(*touched);
        steps_ = 0;
        left_ = kStep;
        if (memory.load32(cursor) != *touched) {
            // Only the game moves the light of the cursor. So: to a piece beside it, then one step with the buttons.
            const Vector& to = pieces[*touched];
            for (std::size_t i = 0; i < pieces.size(); ++i) {
                const float x = to[0] - pieces[i][0];
                const float z = to[2] - pieces[i][2];
                if (std::abs(x) + std::abs(z) > 1.1F || (std::abs(x) > 0.1F) == (std::abs(z) > 0.1F)) continue;
                memory.store32(cursor, static_cast<std::uint32_t>(i));
                step_ = std::abs(x) > 0.1F ? (x > 0 ? pspweb::pad::kRight : pspweb::pad::kLeft) : (z > 0 ? pspweb::pad::kDown : pspweb::pad::kUp);
                left_ = 2 * kStep;
                break;
            }
        }
    }
    if (left_ == 0) return;
    if (left_ == kStep && memory.load32(puzzle + (memory.load32(puzzle) == kWires ? kWiresCursor : kLasersCursor)) != target_) {
        // The game ignores directions for a moment after a detector. Again, and never Cross on the wrong piece.
        left_ = ++steps_ < 6 ? 2 * kStep : 0;
        if (left_ == 0) return;
    }
    if ((left_ - 1) % kStep >= kRelease) pad.buttons |= left_ > kStep ? step_ : pspweb::pad::kCross;
    --left_;
}

void DirectTouch::pull(const GuestMemory& memory, Pad& pad, std::uint32_t puzzle, bool touched) {
    const std::uint32_t front = memory.load32(puzzle + kRodInFront);
    if (front >= std::min(memory.load32(puzzle + kRodCount), kMostRods)) return;
    const std::uint32_t rod = puzzle + kRodList + front * kRodSize;
    const float out = load_float(memory, rod + kRodPull);
    const bool done = memory.load32(rod + kRodState) == 0;
    const auto turn = [&](bool right) {
        step_ = right ? pspweb::pad::kRight : pspweb::pad::kLeft;
        left_ = kTurnPress;
        hand_ = Hand::kTurning;
    };
    if (touched) from_ = {pad.finger_x, pad.finger_y}, last_ = from_, hand_ = Hand::kFree, held_ = true;
    if (pad.finger && held_) {
        last_ = {pad.finger_x, pad.finger_y};
        const float x = last_.x - from_.x;
        const float y = last_.y - from_.y;
        if (hand_ != Hand::kPulling && std::abs(x) > kTurnStart && std::abs(x) > std::abs(y)) {
            turn(x < 0);  // the detonator follows the finger
            from_ = last_;
        } else if (hand_ == Hand::kFree && y > kPullStart && !done) {
            hand_ = Hand::kPulling;
            pulled_ = out;
            pulled_rod_ = front;
        }
        // The game pulls it back in as soon as nobody holds it.
        if (hand_ == Hand::kPulling && front == pulled_rod_ && !done && (last_.y > kScreenEnd || out < pulled_ + y / kPullPixels)) pad.y = 255;
    } else if (held_) {
        held_ = false;
        if (hand_ == Hand::kFree && last_.x < kFrontLeft) turn(false);
        else if (hand_ == Hand::kFree && last_.x > kFrontRight) turn(true);
    }
    if (left_ == 0) return;
    pad.buttons |= step_;
    --left_;
}

void DirectTouch::drag(const GuestMemory& memory, Pad& pad, std::uint32_t puzzle) {
    const std::uint32_t mirror = memory.load32(puzzle + kMirror);
    if (!pad.finger || !is_pointer(mirror)) return;
    const auto point = Camera(memory, puzzle).see(load_vector(memory, mirror + kPosition));
    if (!point) return;
    // It is heavy: the way it still needs to stop counts as done, so that the other button brakes in time.
    const float speed = load_float(memory, puzzle + kMirrorSpeed);
    const float left = (pad.finger_x - point->x) / point->unit - speed * std::abs(speed) * 0.07F;
    if (left > 0.15F) pad.buttons |= pspweb::pad::kRight;
    if (left < -0.15F) pad.buttons |= pspweb::pad::kLeft;
}

}  // namespace bomb2k5
