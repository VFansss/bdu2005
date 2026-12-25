#include "settings.hpp"

#include <fstream>
#include <string>

namespace bomb2k5 {
namespace {

// Until version 0.1.0 "auto" was written without the player choosing it, so that word now means the default, 60.
constexpr const char* kAutomatic = "automatic";

std::string size(int scale) { return std::to_string(480 * scale) + " x " + std::to_string(272 * scale); }

}  // namespace

std::array<Settings::Text, Settings::kRows> Settings::describe(int in_use, int max_scale) const {
    const auto on_off = [](bool on) { return std::string(on ? "On" : "Off"); };
    return {{
        {"Frame rate", rate == RateMode::k30 ? "30 FPS" : rate == RateMode::k60 ? "60 FPS" : "Automatic"},
        {"FPS counter", on_off(show_fps)},
        {"Resolution", max_scale <= 1 ? size(1) + " (no 3D card)"
                       : scale == 0   ? "Automatic (" + size(in_use) + ")"
                                      : "x" + std::to_string(scale) + " (" + size(scale) + ")"},
        {"Skip intro", on_off(skip_intro)},
        {"Full screen", on_off(fullscreen)},
    }};
}

bool Settings::change(std::size_t row, int by, int max_scale) {
    constexpr std::array kRates{RateMode::kAutomatic, RateMode::k30, RateMode::k60};
    switch (row) {
        case kRate: {
            const std::size_t now = rate == RateMode::k30 ? 1 : rate == RateMode::k60 ? 2 : 0;
            rate = kRates[(now + (by < 0 ? 2 : 1)) % 3];
            return true;
        }
        case kFps: show_fps = !show_fps; return true;
        case kScale:
            if (max_scale <= 1) return false;
            scale = (scale + by + max_scale + 1) % (max_scale + 1);
            return true;
        case kIntro: skip_intro = !skip_intro; return true;
        case kFull: fullscreen = !fullscreen; return true;
        default: return false;
    }
}

void Settings::load(const std::filesystem::path& file) {
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        const std::string name = line.substr(0, equal);
        const std::string value = line.substr(equal + 1);
        if (name == "frame_rate") rate = value == "30" ? RateMode::k30 : value == kAutomatic ? RateMode::kAutomatic : RateMode::k60;
        else if (name == "resolution") scale = value.size() == 1 && value[0] >= '1' && value[0] <= '9' ? value[0] - '0' : 0;
        else if (name == "fps_counter") show_fps = value == "1";
        else if (name == "skip_intro") skip_intro = value == "1";
        else if (name == "full_screen") fullscreen = value == "1";
    }
}

void Settings::save(const std::filesystem::path& file) const {
    std::ofstream out(file, std::ios::trunc);
    out << "frame_rate=" << (rate == RateMode::k30 ? "30" : rate == RateMode::k60 ? "60" : kAutomatic) << '\n'
        << "resolution=" << (scale == 0 ? "auto" : std::to_string(scale)) << '\n'
        << "fps_counter=" << show_fps << '\n'
        << "skip_intro=" << skip_intro << '\n'
        << "full_screen=" << fullscreen << '\n';
}

}  // namespace bomb2k5
