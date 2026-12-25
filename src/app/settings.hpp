#pragma once

#include "frame_rate.hpp"

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>

namespace bomb2k5 {

/// What the player chooses in the settings menu, kept in a text file beside the saves.
struct Settings {
    RateMode rate = RateMode::k60;
    int scale = 0;  // internal resolution in PSP screens; 0: as sharp as the window needs
#ifdef __ANDROID__
    bool show_fps = true;
#else
    bool show_fps = false;
#endif
    bool fullscreen = false;
    bool skip_intro = false;  // no movies at the start; from the next one

    enum Row : std::size_t { kRate, kFps, kScale, kIntro, kFull, kRows };
    struct Text {
        std::string name;
        std::string value;
    };
    /// What the menus write. `in_use`: the resolution of now, for the automatic one. `max_scale` 1: it cannot change.
    [[nodiscard]] std::array<Text, kRows> describe(int in_use, int max_scale) const;
    /// The next value (`by` 1) or the one before (-1) of a row. False when it cannot change.
    bool change(std::size_t row, int by, int max_scale);

    /// Missing or wrong lines keep their default.
    void load(const std::filesystem::path& file);
    void save(const std::filesystem::path& file) const;
};

}  // namespace bomb2k5
