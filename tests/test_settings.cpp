// The settings menu of the window, without a window. With a file name it also writes the picture (PPM).
#include "overlay.hpp"
#include "settings.hpp"

#include <SDL3/SDL.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (ok) return;
    ++failures;
    std::cerr << "[FAIL] " << what << '\n';
}

void write(const std::string& file, const std::vector<std::uint8_t>& rgba) {
    std::ofstream out(file, std::ios::binary);
    out << "P6\n480 272\n255\n";
    for (std::size_t i = 0; i < rgba.size(); i += 4)
        for (std::size_t c = 0; c < 3; ++c) out.put(static_cast<char>(rgba[i + c] * rgba[i + 3] / 255));
}

}  // namespace

int main(int argc, char** argv) {
    using bdu2005::RateMode;
    using Key = bdu2005::Overlay::Key;
    const std::string pictures = argc > 1 ? argv[1] : "";
    bdu2005::Settings settings;

    const auto file = std::filesystem::temp_directory_path() / "bdu2005-test-settings.txt";
    settings = {RateMode::k60, 3, true, true};
    settings.save(file);
    bdu2005::Settings again;
    again.load(file);
    check(again.rate == RateMode::k60 && again.scale == 3 && again.show_fps && again.fullscreen, "settings survive");
    std::ofstream(file) << "resolution=lots\nnonsense\nframe_rate=1000\n";
    again = {};
    again.load(file);
    check(again.scale == 0 && again.rate == RateMode::kAutomatic, "wrong lines keep the default");
    std::filesystem::remove(file);

    settings = {};
    bdu2005::Overlay overlay;
    const auto state = [&](int max_scale, bool debug) { return bdu2005::Overlay::State{settings, 2, max_scale, 30, 100, debug, debug ? std::optional<std::uint32_t>(1234) : std::nullopt}; };
    check(!overlay.update(state(4, false)) && overlay.picture() == nullptr, "nothing covers the game");
    overlay.open();
    check(overlay.update(state(4, false)) && overlay.picture() != nullptr, "the menu shows");
    check(!overlay.update(state(4, false)), "and is drawn once");
    check(overlay.press(Key::kRight, settings, 4) && settings.rate == RateMode::k30, "30");
    check(overlay.press(Key::kRight, settings, 4) && settings.rate == RateMode::k60, "60");
    check(overlay.press(Key::kRight, settings, 4) && settings.rate == RateMode::kAutomatic, "and automatic again");
    check(overlay.press(Key::kLeft, settings, 4) && settings.rate == RateMode::k60, "backwards too");
    overlay.press(Key::kDown, settings, 4);
    check(overlay.press(Key::kConfirm, settings, 4) && settings.show_fps, "the counter");
    overlay.press(Key::kDown, settings, 4);
    if (!pictures.empty() && overlay.update(state(4, false))) write(pictures + ".auto.ppm", *overlay.picture());
    check(!overlay.press(Key::kRight, settings, 1) && settings.scale == 0, "software drawing has one resolution");
    if (!pictures.empty() && overlay.update(state(1, true))) write(pictures + ".software.ppm", *overlay.picture());
    for (int i = 1; i <= 4; ++i) check(overlay.press(Key::kRight, settings, 4) && settings.scale == i, "each resolution");
    if (!pictures.empty() && overlay.update(state(4, true))) write(pictures + ".x4.ppm", *overlay.picture());
    check(overlay.press(Key::kRight, settings, 4) && settings.scale == 0, "and automatic after the last");
    overlay.press(Key::kDown, settings, 4);
    check(overlay.press(Key::kRight, settings, 4) && settings.fullscreen, "full screen");
    overlay.press(Key::kDown, settings, 4);
    check(!overlay.press(Key::kConfirm, settings, 4) && !overlay.is_open(), "back to the game");
    overlay.say("DEBUG MODE: separate saves, F10 defuses a module", 2);
    check(overlay.update(state(4, true)) && overlay.picture() != nullptr, "a message shows");
    if (!pictures.empty()) write(pictures + ".message.ppm", *overlay.picture());
    settings.show_fps = false;
    overlay.tick();
    overlay.tick();
    check(overlay.update(state(4, true)) && overlay.picture() == nullptr, "and goes away");
    return failures == 0 ? 0 : 1;
}
