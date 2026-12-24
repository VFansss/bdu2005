#include "audio.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <iostream>
#include <vector>

namespace bdu2005 {
namespace {

constexpr int kRate = 44100;
constexpr int kBytesPerFrame = 4;
constexpr double kTargetMs = 60;
constexpr double kMaximumMs = 200;  // after a pause of the whole program: catch up at once
constexpr double kMaximumBend = 0.005;

}  // namespace

Audio::Audio() {
    const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, kRate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream_ == nullptr) {
        std::cerr << "[audio] no sound: " << SDL_GetError() << '\n';
        return;
    }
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
    if (!primed_ || queued_ms <= 0) {
        if (primed_) ++gaps_;
        primed_ = true;
        refill();
    } else if (queued_ms > kMaximumMs) {
        SDL_ClearAudioStream(stream_);
        refill();
    } else {
        level_ms_ += (queued_ms - level_ms_) * 0.05;  // the card takes sound in blocks: look at the average
    }
    const double bend = std::clamp((level_ms_ - kTargetMs) / kTargetMs * 0.01, -kMaximumBend, kMaximumBend);
    SDL_SetAudioStreamFrequencyRatio(stream_, static_cast<float>(1.0 + bend));
    SDL_PutAudioStreamData(stream_, samples, static_cast<int>(frames * kBytesPerFrame));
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
