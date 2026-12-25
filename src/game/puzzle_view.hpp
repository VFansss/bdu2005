#pragma once

#include "psprecomp/guest_memory.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace bomb2k5 {

using Vector = std::array<float, 3>;

// In every puzzle: where the camera stands and, after it, its rotation as a quaternion, both seen from the puzzle.
constexpr std::uint32_t kCamera = 0x580;
// In every piece: its position in the puzzle.
constexpr std::uint32_t kPosition = 0x30;
// And the pointer to what draws it, with its name and a byte that is 0 while it moves.
constexpr std::uint32_t kNode = 0x14D0;
constexpr std::uint32_t kNodeName = 0x104;
constexpr std::uint32_t kNodeStill = 0x4AD;
constexpr std::uint32_t kNodeFree = 0x4AC;  // 0: the game does not let choose it
// In the piece itself: a byte that is 0 when it is hidden, and what it is attached to, which may be hidden too.
constexpr std::uint32_t kShown = 0x80;
constexpr std::uint32_t kParent = 0x70;

/// Not in the last pages of the memory: what is read beside a piece, up to `kNode`, must be inside too.
constexpr bool is_pointer(std::uint32_t value) { return value >= 0x08800000 && value < 0x09FFE000 && value % 4 == 0; }
static_assert(is_pointer(0x08800000) && !is_pointer(0x0A000000 - kNode) && !is_pointer(0x0A000000 - kNode - kPosition));

inline float load_float(const psprecomp::GuestMemory& memory, std::uint32_t address) {
    float value = 0;
    const std::uint32_t bits = memory.load32(address);
    static_assert(sizeof value == sizeof bits);
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

inline Vector load_vector(const psprecomp::GuestMemory& memory, std::uint32_t address) {
    return {load_float(memory, address), load_float(memory, address + 4), load_float(memory, address + 8)};
}

inline bool is_moving(const psprecomp::GuestMemory& memory, std::uint32_t piece) {
    const std::uint32_t node = is_pointer(piece) ? memory.load32(piece + kNode) : 0;
    return is_pointer(node) && memory.load8(node + kNodeStill) == 0;
}

/// The same questions as the game's own search for the piece in a direction (0x0881F5A0).
inline bool can_choose(const psprecomp::GuestMemory& memory, std::uint32_t piece) {
    const std::uint32_t node = is_pointer(piece) ? memory.load32(piece + kNode) : 0;
    if (!is_pointer(node) || memory.load8(node + kNodeFree) == 0) return false;
    for (int depth = 0; is_pointer(piece) && depth < 16; ++depth, piece = memory.load32(piece + kParent))
        if (memory.load8(piece + kShown) == 0) return false;
    return true;
}

inline float dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/// Turns a position in the puzzle into a point of the 480x272 picture. The camera looks along its +z, with +x to the left.
class Camera {
public:
    /// `camera`: where it is in the puzzle, for those that have one of their own.
    Camera(const psprecomp::GuestMemory& memory, std::uint32_t puzzle, std::uint32_t camera = kCamera) : place_(load_vector(memory, puzzle + camera)) {
        const Vector v = load_vector(memory, puzzle + camera + 16);
        const float w = load_float(memory, puzzle + camera + 28);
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

    /// The position at that height under a point of the picture.
    [[nodiscard]] std::optional<Vector> under(float x, float y, float height = 0) const {
        Vector ray{};
        for (std::size_t i = 0; i < ray.size(); ++i) ray[i] = ahead_[i] + left_[i] * (240 - x) / kLens + up_[i] * (136 - y) / kLens;
        const float reach = (height - place_[1]) / ray[1];
        if (!(reach > 0)) return std::nullopt;
        return Vector{place_[0] + ray[0] * reach, height, place_[2] + ray[2] * reach};
    }

private:
    static constexpr float kLens = 328.33F;  // 136 / tan(22.5 degrees): every puzzle has the same lens

    Vector place_;
    Vector left_{};
    Vector up_{};
    Vector ahead_{};
};

}  // namespace bomb2k5
