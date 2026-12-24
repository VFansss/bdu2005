#include "direct_touch.hpp"

#include "cheats.hpp"

#include "kernel.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <utility>
#include <vector>

namespace bdu2k5 {
namespace {

using psprecomp::GuestMemory;
using Vector = std::array<float, 3>;

// Where the puzzle begins in its module, and the first word there in ULUS-10016: the table of functions of its class.
constexpr std::uint32_t kPuzzle = 0x20;
constexpr std::uint32_t kWires = 0x08987190;
constexpr std::uint32_t kDeflector = 0x08987C50;
constexpr std::uint32_t kLasers = 0x08988460;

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
        left_ = 0;
        return;
    }
    if (touched) waiting_ = Tap{pad.finger_x, pad.finger_y};
    if (memory.load32(puzzle_) == kDeflector) drag(memory, pad, puzzle_);
    else tap(memory, pad, puzzle_);
}

void DirectTouch::tap(GuestMemory& memory, Pad& pad, std::uint32_t puzzle) {
    if (left_ == 0 && waiting_) {
        const Tap at = *std::exchange(waiting_, std::nullopt);
        const std::uint32_t kind = memory.load32(puzzle);
        if (kind != kWires && kind != kLasers) return;
        const Camera camera(memory, puzzle);
        const auto pieces = find_pieces(memory, puzzle);
        std::optional<std::size_t> touched;
        float best = 0.6F;  // pieces are about one unit apart: further than this is outside the board
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            const auto point = camera.see(pieces[i]);
            if (!point) continue;
            const float away = std::hypot(point->x - at.x, point->y - at.y) / point->unit;
            if (away < best) best = away, touched = i;
        }
        if (!touched) return;
        const std::uint32_t cursor = puzzle + (kind == kWires ? kWiresCursor : kLasersCursor);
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
    if ((left_ - 1) % kStep >= kRelease) pad.buttons |= left_ > kStep ? step_ : pspweb::pad::kCross;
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

}  // namespace bdu2k5
