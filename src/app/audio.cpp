#include "audio.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace bdu2005 {
namespace {

constexpr int kRate = 44100;
constexpr int kBytesPerFrame = 4;
constexpr double kTargetMs = 60;
constexpr double kMaximumMs = 200;  // after a pause of the whole program: catch up at once
constexpr double kMaximumBend = 0.005;
constexpr double kEmptyMs = 2;      // SDL keeps a few samples for itself, so the queue never reads zero
constexpr double kScarceMs = 25;    // below this the computer is too slow: a lower tone is better than crackles
constexpr double kSlowest = 0.85;

}  // namespace

Audio::Audio() { connect(); }

void Audio::connect() {
    if (stream_ != nullptr) return;
    const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, kRate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream_ == nullptr) {
        std::cerr << "[audio] no sound: " << SDL_GetError() << '\n';
        return;
    }
    primed_ = false;
    SDL_ResumeAudioStreamDevice(stream_);
}

Audio::~Audio() {
    if (stream_ != nullptr) SDL_DestroyAudioStream(stream_);
}

void Audio::refill() {
    const std::vector<std::int16_t> silence(static_cast<std::size_t>(kRate * kTargetMs / 1000) * 2);
    SDL_PutAudioStreamData(stream_, silence.data(), static_cast<int>(silence.size() * sizeof(std::int16_t)));
    level_ms_ = kTargetMs;
}

void Audio::play(const std::int16_t* samples, std::uint32_t frames) {
    if (stream_ == nullptr || frames == 0) return;
    const double queued_ms = SDL_GetAudioStreamQueued(stream_) * 1000.0 / (kRate * kBytesPerFrame);
    if (!primed_ || queued_ms <= kEmptyMs) {
        if (primed_) ++gaps_;
        primed_ = true;
        refill();
    } else if (queued_ms > kMaximumMs) {
        SDL_ClearAudioStream(stream_);
        refill();
    } else {
        level_ms_ += (queued_ms - level_ms_) * 0.05;  // the card takes sound in blocks: look at the average
    }
    double speed = 1.0 + std::clamp((level_ms_ - kTargetMs) / kTargetMs * 0.01, -kMaximumBend, kMaximumBend);
    if (level_ms_ < kScarceMs) speed = std::max(kSlowest, speed - (kScarceMs - level_ms_) / kScarceMs * 0.25);
    SDL_SetAudioStreamFrequencyRatio(stream_, static_cast<float>(speed));
    if (chime_.empty()) {
        SDL_PutAudioStreamData(stream_, samples, static_cast<int>(frames * kBytesPerFrame));
        return;
    }
    std::vector<std::int16_t> mixed(samples, samples + static_cast<std::size_t>(frames) * 2);
    const std::size_t count = std::min<std::size_t>(chime_.size(), frames);
    for (std::size_t i = 0; i < count * 2; ++i)
        mixed[i] = static_cast<std::int16_t>(std::clamp(mixed[i] / 2 + chime_[i / 2], -32768, 32767));
    chime_.erase(chime_.begin(), chime_.begin() + static_cast<std::ptrdiff_t>(count));
    SDL_PutAudioStreamData(stream_, mixed.data(), static_cast<int>(frames * kBytesPerFrame));
}

// The same notes as hell2k (C5, E5, G5, C6). Mixed with the game's sound: queued after it, they would
// overfill the reserve.
void Audio::chime() {
    constexpr int kNote = kRate * 85 / 1000;
    chime_.clear();
    for (const double pitch : {523.25, 659.25, 783.99, 1046.50}) {
        for (int i = 0; i < kNote; ++i) {
            const double t = 2 * 3.141592653589793 * pitch * i / kRate;
            const double volume = i < 160 ? i / 160.0 : std::exp(-5.0 * i / kNote);
            chime_.push_back(static_cast<std::int16_t>((std::sin(t) * 0.7 + std::sin(2 * t) * 0.3) * volume * 12000));
        }
    }
}

void Audio::set_paused(bool paused) {
    if (stream_ == nullptr) return;
    if (paused) {
        SDL_PauseAudioStreamDevice(stream_);
    } else {
        SDL_ClearAudioStream(stream_);
        primed_ = false;
        SDL_ResumeAudioStreamDevice(stream_);
    }
}

}  // namespace bdu2005
