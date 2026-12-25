#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bomb2k5 {

constexpr std::string_view kSaveFolder = "ULUS10016", kSaveFile = "BOMBSAVE.BIN";

/// What is inside a save: docs/SAVEDATA.md. The same as web/saves.js and SaveSummary.java, which read what `json` writes.
struct SaveSummary {
    struct Part { std::string_view key; std::string_view label; int total; };
    static constexpr std::array<Part, 4> kParts{{{"story", "Story", 10}, {"challenges", "Challenges", 10}, {"arcade", "Arcade", 4}, {"records", "Records", 35}}};

    struct Profile {
        std::string name;
        std::array<int, kParts.size()> parts{};
        bool special = false;  // the story is finished
    };

    std::int64_t saved_at = 0;  // milliseconds since 1970
    std::string sha256;         // written by who has the bytes
    std::array<std::optional<Profile>, 3> profiles;

    /// Nothing when the bytes are not a save that the game would load.
    static std::optional<SaveSummary> read(std::span<const std::uint8_t> save, std::int64_t saved_at);
    [[nodiscard]] std::string json() const;
    /// From another device: nothing in it is taken for granted.
    static std::optional<SaveSummary> from_json(std::string_view text);
};

/// What is lost when `after` replaces `before`, in words: "2 story of ANN", "profile BOB".
std::vector<std::string> losses(const SaveSummary& before, const SaveSummary& after);

std::array<std::uint8_t, 16> md5(std::span<const std::uint8_t> data);

}  // namespace bomb2k5
