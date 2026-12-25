#pragma once

#include "name_keyboard.hpp"
#include "settings.hpp"
#include "sync_screen.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct SDL_FRect;
struct SDL_Renderer;
struct SDL_Surface;

namespace bomb2k5 {

/// What the program writes over the game: the settings menu, the keyboard for a name, Memory Card Sync, the FPS counter and short messages.
/// A picture as large as the PSP's screen, with transparency.
class Overlay {
public:
    enum class Key { kUp, kDown, kLeft, kRight, kConfirm, kBack };

    Overlay();
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void open() { open_ = true; row_ = 0; }
    void close() { open_ = false; }
    [[nodiscard]] bool is_open() const { return open_; }
    /// True when a setting changed. `max_scale` 1: the resolution cannot change on this computer.
    bool press(Key key, Settings& settings, int max_scale);
    /// The same for a click or a finger, in pixels of 480x272: a row goes to its next value, its `<` to the one before.
    bool tap(float x, float y, Settings& settings, int max_scale);

    /// Shows a message over the game for some seconds.
    void say(std::string text, int vblanks);
    void tick() { if (message_left_ > 0) --message_left_; }

    struct State {
        const Settings& settings;
        int scale;      // in use now
        int max_scale;
        int fps;
        int speed;      // percent
        bool debug;
        std::optional<std::uint32_t> seed;  // of the bomb being played, shown in debug mode
        const NameKeyboard* keyboard = nullptr;  // over everything else, while there is one
        const SyncScreen::View* sync = nullptr;  // the same
    };
    /// Draws again if something changed, and then returns true.
    bool update(const State& state);
    /// RGBA, 480x272, or null when there is nothing to show.
    [[nodiscard]] const std::vector<std::uint8_t>* picture() const { return drawn_.empty() ? nullptr : &pixels_; }

private:
    void draw(const State& state);
    void draw(const NameKeyboard& keyboard);
    void draw(const SyncScreen::View& sync);
    void draw(const SyncScreen::Card& card, float x);
    void large(float middle, float y, const std::string& what, float size, std::uint32_t rgb);
    void text(float x, float y, const std::string& what, std::uint32_t rgb);
    void fill(const SDL_FRect& box, std::uint32_t rgb);
    void plate(float x, float y, float w, float h, std::uint8_t alpha);

    SDL_Surface* surface_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    std::vector<std::uint8_t> pixels_;
    std::string drawn_;  // what `pixels_` shows; empty: nothing
    std::string message_;
    int message_left_ = 0;
    bool open_ = false;
    int row_ = 0;
};

}  // namespace bomb2k5
