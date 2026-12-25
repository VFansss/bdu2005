#include "overlay.hpp"

#include "player_name.hpp"

#include <SDL3/SDL.h>

#include <cstring>
#include <stdexcept>
#include <utility>

namespace bomb2k5 {
namespace {

/// On Android the frame rate is above the picture, with the buttons on the screen.
bool shows_fps([[maybe_unused]] const Overlay::State& s) {
#ifdef __ANDROID__
    return false;
#else
    return s.settings.show_fps;
#endif
}

constexpr int kWidth = 480;
constexpr int kHeight = 272;
constexpr float kLetter = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;
constexpr std::uint32_t kInk = 0xECE7DB, kQuiet = 0xA3AAAE, kAccent = 0xFF6A45, kKey = 0x343A46, kDark = 0x101218;

constexpr int kReturn = Settings::kRows, kRows = kReturn + 1;

}  // namespace

Overlay::Overlay() : pixels_(static_cast<std::size_t>(kWidth) * kHeight * 4) {
    surface_ = SDL_CreateSurfaceFrom(kWidth, kHeight, SDL_PIXELFORMAT_RGBA32, pixels_.data(), kWidth * 4);
    renderer_ = surface_ == nullptr ? nullptr : SDL_CreateSoftwareRenderer(surface_);
    if (renderer_ == nullptr) throw std::runtime_error(std::string("the settings menu cannot be drawn: ") + SDL_GetError());
}

Overlay::~Overlay() {
    SDL_DestroyRenderer(renderer_);
    SDL_DestroySurface(surface_);
}

bool Overlay::press(Key key, Settings& settings, int max_scale) {
    if (key == Key::kUp) row_ = (row_ + kRows - 1) % kRows;
    if (key == Key::kDown) row_ = (row_ + 1) % kRows;
    if (key == Key::kBack || (key == Key::kConfirm && row_ == kReturn)) close();
    if (key != Key::kLeft && key != Key::kRight && key != Key::kConfirm) return false;
    return settings.change(static_cast<std::size_t>(row_), key == Key::kLeft ? -1 : 1, max_scale);
}

void Overlay::say(std::string text, int vblanks) {
    message_ = std::move(text);
    message_left_ = vblanks;
}

bool Overlay::update(const State& s) {
    const bool message = message_left_ > 0 && !open_;
    const bool visible = open_ || message || shows_fps(s) || s.keyboard != nullptr;
    std::string now = !visible ? "" : std::to_string(open_ ? row_ : -1) + '|' + std::to_string(static_cast<int>(s.settings.rate)) + '|' +
                            std::to_string(s.settings.scale) + '|' + std::to_string(s.scale) + '|' + std::to_string(s.max_scale) + '|' +
                            (shows_fps(s) ? std::to_string(s.fps) + '/' + std::to_string(s.speed) : "") + '|' +
                            (s.settings.fullscreen ? 'F' : '-') + (s.settings.skip_intro ? 'S' : '-') + (s.debug ? 'D' + std::to_string(s.seed.value_or(0)) : "-") + (message ? message_ : "");
    if (s.keyboard != nullptr) {
        now += "|name " + s.keyboard->text();
        for (const auto& key : s.keyboard->keys()) now += key.selected ? '>' + key.label : key.on ? "+" : key.label;
    }
    if (now == drawn_) return false;
    drawn_ = now;
    if (visible) draw(s);
    return true;
}

void Overlay::text(float x, float y, const std::string& what, std::uint32_t rgb) {
    SDL_SetRenderDrawColor(renderer_, static_cast<Uint8>(rgb >> 16), static_cast<Uint8>(rgb >> 8), static_cast<Uint8>(rgb), 255);
    SDL_RenderDebugText(renderer_, x, y, what.c_str());
}

void Overlay::plate(float x, float y, float w, float h, std::uint8_t alpha) {
    const SDL_FRect box{x, y, w, h};
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer_, 16, 18, 24, alpha);
    SDL_RenderFillRect(renderer_, &box);
}

void Overlay::fill(const SDL_FRect& box, std::uint32_t rgb) {
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer_, static_cast<Uint8>(rgb >> 16), static_cast<Uint8>(rgb >> 8), static_cast<Uint8>(rgb), 255);
    SDL_RenderFillRect(renderer_, &box);
}

void Overlay::draw(const State& s) {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 0);
    SDL_RenderClear(renderer_);
    if (open_) {
        plate(0, 0, kWidth, kHeight, 150);
        plate(40, 36, 400, 200, 235);
        text(56, 50, "SETTINGS", kAccent);
        const auto rows = s.settings.describe(s.scale, s.max_scale);
        for (int i = 0; i < kRows; ++i) {
            const auto [name, value] = i == kReturn ? Settings::Text{"Back to the game", ""} : rows[static_cast<std::size_t>(i)];
            const float y = 72.0f + static_cast<float>(i) * 17;
            const bool here = i == row_;
            const bool fixed = i == Settings::kScale && s.max_scale <= 1;
            text(56, y, (here ? "> " : "  ") + name, here ? kAccent : kInk);
            if (!value.empty()) text(200, y, here && !fixed ? "< " + value + " >" : "  " + value, fixed ? kQuiet : kInk);
        }
        text(56, 188, s.debug ? "Debug mode: own saves, F10 defuses a module" : "", kAccent);
        if (s.debug && s.seed) text(56, 200, "Seed of this bomb: " + std::to_string(*s.seed), kInk);
        text(56, 216, "Arrows: choose and change   F1 or Esc: close", kQuiet);
    }
    if (shows_fps(s)) {
        const std::string count = std::to_string(s.fps) + " FPS " + std::to_string(s.speed) + "%";
        const float w = static_cast<float>(count.size()) * kLetter;
        plate((kWidth - w) / 2 - 4, 2, w + 8, kLetter + 4, 170);
        text((kWidth - w) / 2, 4, count, s.speed >= 97 ? 0x7FD18B : kAccent);
    }
    if (message_left_ > 0 && !open_) {
        const float w = static_cast<float>(message_.size()) * kLetter;
        plate((kWidth - w) / 2 - 8, 20, w + 16, kLetter + 12, 215);
        text((kWidth - w) / 2, 26, message_, kInk);
    }
    if (s.keyboard != nullptr) draw(*s.keyboard);
    SDL_FlushRenderer(renderer_);
}

void Overlay::draw(const NameKeyboard& keyboard) {
    const auto centred = [&](const std::string& what, float y, std::uint32_t rgb) {
        text((kWidth - static_cast<float>(what.size()) * kLetter) / 2, y, what, rgb);
    };
    plate(0, 0, kWidth, kHeight, 225);
    centred("NAME OF THE PROFILE", 16, kAccent);

    // The name, twice as large, with a line under each place it may use. Without one the default is there in grey.
    const bool empty = keyboard.text().empty();
    const std::string shown = empty ? std::string(kDefaultName) : keyboard.text();
    const auto places = static_cast<float>(keyboard.limit());
    const float size = places * kLetter * 2 <= 400 ? 2 : 1;
    const float left = (kWidth - places * kLetter * size) / 2;
    SDL_SetRenderScale(renderer_, size, size);
    text(left / size, 40 / size, shown.substr(0, keyboard.limit()), empty ? kQuiet : kInk);
    SDL_SetRenderScale(renderer_, 1, 1);
    for (std::size_t i = 0; i < keyboard.limit(); ++i) {
        const SDL_FRect line{left + static_cast<float>(i) * kLetter * size + 1, 62, kLetter * size - 2, 2};
        fill(line, i == keyboard.text().size() ? kAccent : kKey);
    }

    for (const auto& key : keyboard.keys()) {
        fill({key.x, key.y, key.w, key.h}, key.selected ? kAccent : kKey);
        const auto width = static_cast<float>(key.label.size()) * kLetter;
        text(key.x + (key.w - width) / 2, key.y + (key.h - kLetter) / 2, key.label, key.selected ? kDark : key.on ? kAccent : kInk);
    }
    centred("Cross: letter  Square: delete  L/R: shift", 242, kQuiet);
    centred("Start: done  Circle: cancel  Or just type", 256, kQuiet);
}

}  // namespace bomb2k5
