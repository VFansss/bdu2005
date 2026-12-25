#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

namespace bomb2k5 {

/// Where the brightness and the two colours of a decoded 4:2:0 picture are in its bytes.
struct MovieLayout {
    struct Plane {
        std::size_t offset = 0;
        std::size_t step = 1;   // from a pixel to the next
        std::size_t pitch = 0;  // from a row to the next
    };
    Plane light, u, v;

    /// `pitch` and `rows` are those of the brightness. `mixed`: the two colours alternate, as in NV12.
    static MovieLayout of(std::size_t pitch, std::size_t rows, bool mixed) {
        const std::size_t lights = pitch * rows;
        if (mixed) return {{0, 1, pitch}, {lights, 2, pitch}, {lights + 1, 2, pitch}};
        return {{0, 1, pitch}, {lights, 1, pitch / 2}, {lights + lights / 4, 1, pitch / 2}};
    }

    /// Reads "image-data", with which Android describes a picture whatever its colour format is called: MediaImage2 of
    /// its VideoAPI.h, all numbers of 32 bits. Nothing when it is not 8 bit 4:2:0 of at least this size.
    static std::optional<MovieLayout> read(std::span<const std::uint8_t> image, std::uint32_t width, std::uint32_t height) {
        constexpr std::size_t kHeader = 6, kPlane = 5;  // type, planes, width, height, bits, bits used; offset, step, pitch, and two divisors
        std::uint32_t n[kHeader + 3 * kPlane];
        if (image.size() < sizeof n) return std::nullopt;
        std::memcpy(n, image.data(), sizeof n);
        constexpr std::uint32_t kYuv = 1;
        if (n[0] != kYuv || n[1] < 3 || n[2] < width || n[3] < height || n[4] != 8 || n[5] != 8) return std::nullopt;
        Plane planes[3];
        for (std::size_t i = 0; i < 3; ++i) {
            const std::uint32_t* p = n + kHeader + i * kPlane;
            const std::uint32_t half = i == 0 ? 1 : 2;
            if (p[1] == 0 || p[1] > 4 || p[2] < width / half || p[2] > 1u << 16 || p[3] != half || p[4] != half) return std::nullopt;
            planes[i] = {p[0], p[1], p[2]};
        }
        return MovieLayout{planes[0], planes[1], planes[2]};
    }

    /// Copies the picture without gaps: brightness, then each colour. What is missing at the end stays 0.
    [[nodiscard]] std::vector<std::uint8_t> pack(std::span<const std::uint8_t> from, std::size_t width, std::size_t height) const {
        std::vector<std::uint8_t> result(width * height * 3 / 2);
        std::uint8_t* to = result.data();
        const auto copy = [&](const Plane& p, std::size_t w, std::size_t h) {
            for (std::size_t y = 0; y < h; ++y, to += w) {
                const std::size_t start = p.offset + y * p.pitch;
                for (std::size_t x = 0; x < w && start + x * p.step < from.size(); ++x) to[x] = from[start + x * p.step];
            }
        };
        copy(light, width, height);
        copy(u, width / 2, height / 2);
        copy(v, width / 2, height / 2);
        return result;
    }
};

}  // namespace bomb2k5
