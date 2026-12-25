#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace bomb2k5 {

/// A decoded picture: brightness, and two colours at half the size. Rows are `pitch` and `colour_pitch` bytes apart,
/// colours of the same row `step` bytes (2 when they are mixed, as in NV12).
struct YuvPicture {
    const std::uint8_t* light = nullptr;
    const std::uint8_t* u = nullptr;
    const std::uint8_t* v = nullptr;
    std::size_t pitch = 0;
    std::size_t colour_pitch = 0;
    std::size_t step = 1;
    bool full_range = true;  // 0 to 255, as in the PSP's own movies, instead of 16 to 235
};

/// BT.601. `stride` is in pixels.
inline void to_rgba(const YuvPicture& p, std::uint32_t width, std::uint32_t height, std::uint8_t* rgba, std::uint32_t stride) {
    const auto byte = [](int value) { return static_cast<std::uint8_t>(std::clamp(value >> 8, 0, 255)); };
    struct Scale { int black, light, red_v, green_u, green_v, blue_u; };  // 256 is 1
    const Scale s = p.full_range ? Scale{0, 256, 359, 88, 183, 454} : Scale{16, 298, 409, 100, 208, 516};
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint8_t* light = p.light + y * p.pitch;
        const std::uint8_t* row_u = p.u + y / 2 * p.colour_pitch;
        const std::uint8_t* row_v = p.v + y / 2 * p.colour_pitch;
        std::uint8_t* out = rgba + static_cast<std::size_t>(y) * stride * 4;
        for (std::uint32_t x = 0; x < width; ++x, out += 4) {
            const int l = s.light * (light[x] - s.black) + 128;
            const int u = row_u[x / 2 * p.step] - 128;
            const int v = row_v[x / 2 * p.step] - 128;
            out[0] = byte(l + s.red_v * v);
            out[1] = byte(l - s.green_u * u - s.green_v * v);
            out[2] = byte(l + s.blue_u * u);
            out[3] = 255;
        }
    }
}

}  // namespace bomb2k5
