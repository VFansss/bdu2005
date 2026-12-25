// The settings menu of the window, without a window. With a file name it also writes the picture (PPM).
#include "movie_layout.hpp"
#include "overlay.hpp"
#include "settings.hpp"

#include "kernel.hpp"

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
    using bomb2k5::RateMode;
    using Key = bomb2k5::Overlay::Key;
    const std::string pictures = argc > 1 ? argv[1] : "";
    bomb2k5::Settings settings;

    const auto file = std::filesystem::temp_directory_path() / "bomb2k5-test-settings.txt";
    settings = {RateMode::k60, 3, true, true, true};
    settings.save(file);
    bomb2k5::Settings again;
    again.load(file);
    check(again.rate == RateMode::k60 && again.scale == 3 && again.show_fps && again.fullscreen && again.skip_intro, "settings survive");
    std::ofstream(file) << "resolution=lots\nnonsense\nframe_rate=1000\n";
    again = {};
    again.load(file);
    check(again.scale == 0 && again.rate == RateMode::k60, "wrong lines keep the default");
    std::ofstream(file) << "frame_rate=auto\n";
    again.load(file);
    check(again.rate == RateMode::k60, "the automatic that nobody chose became 60");
    again.rate = RateMode::kAutomatic;
    again.save(file);
    again.rate = RateMode::k30;
    again.load(file);
    check(again.rate == RateMode::kAutomatic, "the one that was chosen stays");
    std::filesystem::remove(file);

    {
        using bomb2k5::MovieLayout;
        // A picture of 4 x 2 in rows of 6 bytes, with the colours mixed and v before u, described as Android does.
        const std::vector<std::uint8_t> picture{1, 2, 3, 4, 0, 0, 5, 6, 7, 8, 0, 0, 20, 10, 21, 11};
        std::vector<std::uint32_t> image{1, 3, 4, 2, 8, 8, 0, 1, 6, 1, 1, 13, 2, 6, 2, 2, 12, 2, 6, 2, 2, 0, 0, 0, 0, 0};
        const auto read = [&] { return MovieLayout::read({reinterpret_cast<const std::uint8_t*>(image.data()), image.size() * 4}, 4, 2); };
        const std::vector<std::uint8_t> packed{1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 20, 21};
        check(read() && read()->pack(picture, 4, 2) == packed, "a movie picture with any order of colours");
        image[4] = 10;
        check(!read(), "10 bits are not read as 8");
        check(!MovieLayout::read({}, 4, 2), "no description");
        const std::vector<std::uint8_t> plain{1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 20, 21};
        check(MovieLayout::of(4, 2, false).pack(plain, 4, 2) == packed, "planes one after the other");
        const std::vector<std::uint8_t> nv12{1, 2, 3, 4, 5, 6, 7, 8, 10, 20, 11, 21};
        check(MovieLayout::of(4, 2, true).pack(nv12, 4, 2) == packed, "NV12");
        check(MovieLayout::of(4, 2, true).pack({nv12.data(), 9}, 4, 2).size() == packed.size(), "a picture cut short is not read past its end");
    }

    settings = {};
    settings.rate = RateMode::kAutomatic;
    bomb2k5::Overlay overlay;
    const auto state = [&](int max_scale, bool debug) { return bomb2k5::Overlay::State{settings, 2, max_scale, 30, 100, debug, debug ? std::optional<std::uint32_t>(1234) : std::nullopt}; };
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
    check(overlay.press(Key::kRight, settings, 4) && settings.skip_intro, "skip intro");
    overlay.press(Key::kDown, settings, 4);
    check(overlay.press(Key::kRight, settings, 4) && settings.fullscreen, "full screen");
    overlay.press(Key::kDown, settings, 4);
    check(!overlay.press(Key::kConfirm, settings, 4) && !overlay.is_open(), "back to the game");
    overlay.open();
    const auto rate = settings.rate;
    const bool counter = settings.show_fps;
    check(overlay.tap(220, 76, settings, 4) && settings.rate != rate, "a click changes a value");
    check(overlay.tap(203, 76, settings, 4) && settings.rate == rate, "and on the arrow goes back");
    check(overlay.tap(60, 93, settings, 4) && settings.show_fps != counter, "a click on the name of the second row");
    check(overlay.tap(60, 93, settings, 4) && settings.show_fps == counter, "and again");
    check(!overlay.tap(60, 50, settings, 4) && !overlay.tap(20, 76, settings, 4) && overlay.is_open(), "outside the rows nothing happens");
    check(!overlay.tap(60, 72 + 17 * static_cast<float>(bomb2k5::Settings::kRows), settings, 4) && !overlay.is_open(), "a click goes back to the game");
    overlay.say("DEBUG MODE: separate saves, F10 defuses a module", 2);
    check(overlay.update(state(4, true)) && overlay.picture() != nullptr, "a message shows");
    if (!pictures.empty()) write(pictures + ".message.ppm", *overlay.picture());

    using Keyboard = bomb2k5::NameKeyboard;
    namespace button = pspweb::pad;
    Keyboard name("", 8);
    const auto tap = [&](std::uint32_t buttons, int frames = 1) {
        for (int i = 0; i < frames; ++i) name.update({.buttons = buttons});
        name.update({});
    };
    const auto touch = [&](const std::string& label) {
        for (const auto& key : name.keys())
            if (key.label == label) name.update({.finger = true, .finger_x = key.x + key.w / 2, .finger_y = key.y + key.h / 2});
        name.update({});
    };
    tap(button::kCross, 30);
    check(name.text().empty(), "the button that opened the keyboard does not write");
    tap(button::kCross);
    tap(button::kRight);
    tap(button::kCross);
    check(name.text() == "Qw", "a capital, then small letters");
    tap(button::kR);
    tap(button::kDown);
    tap(button::kCross);
    tap(button::kTriangle);
    tap(button::kSquare);
    check(name.text() == "QwS", "shift, space, delete");
    touch("7");
    touch("Space");
    touch("-");
    check(name.text() == "QwS7 -", "a finger on the keys");
    touch("Shift");
    touch("P");
    for (int i = 0; i < 3; ++i) name.type('x');
    name.type('\n');
    check(name.text() == "QwS7 -Px", "never longer than the game accepts");
    touch("Delete");
    check(name.text() == "QwS7 -P" && name.state() == Keyboard::State::kOpen, "delete");
    if (!pictures.empty()) {
        auto with = state(4, false);
        with.keyboard = &name;
        overlay.update(with);
        write(pictures + ".name.ppm", *overlay.picture());
    }
    for (int i = 0; i < 4; ++i) tap(button::kUp);
    for (int i = 0; i < 4; ++i) name.move(0, 1);
    int selected = 0;
    for (const auto& key : name.keys()) selected += key.selected ? 1 : 0;
    check(selected == 1, "one key is selected, wherever it is");
    const auto place = [&] {
        for (const auto& key : name.keys())
            if (key.selected) return key.label;
        return std::string();
    };
    touch("Delete");
    tap(button::kRight);
    check(place() == "Done", "the wide keys are one step each");
    tap(button::kRight);
    check(place() == "Shift", "and go round");
    touch("q");
    tap(button::kRight, 40);
    check(place() != "w", "holding a direction repeats it");
    tap(button::kStart);
    check(name.state() == Keyboard::State::kDone, "done");
    Keyboard other("Ann", 8);
    other.update({});
    other.update({.buttons = button::kCircle});
    check(other.state() == Keyboard::State::kCancelled && other.text() == "Ann", "cancel");
    {
        auto with = state(4, false);
        with.keyboard = &other;
        check(overlay.update(with) && !overlay.update(with), "the keyboard is drawn once");
        other.erase();
        check(overlay.update(with), "and again when it changes");
    }

    settings.show_fps = false;
    overlay.tick();
    overlay.tick();
    check(overlay.update(state(4, true)) && overlay.picture() == nullptr, "and goes away");
    return failures == 0 ? 0 : 1;
}
