#pragma once

#include <cstdint>
#include <vector>

struct SDL_AudioStream;

namespace bdu2005 {

/// Plays the game's sound (44.1 kHz stereo) with a small reserve. The game's clock and the sound card's
/// never agree exactly: the playback speed follows the reserve by at most 0.5%, which nobody can hear. Only when the computer
/// cannot keep up does it slow down more, instead of crackling.
class Audio {
public:
    Audio();  // without a sound card the game runs silent
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    /// Tries again when there was no sound card. SDL itself follows changes of an existing one.
    void connect();
    void play(const std::int16_t* samples, std::uint32_t frames);
    void set_paused(bool paused);
    /// Four rising notes over the game: debug mode has started.
    void chime();

    /// Times the reserve ran out while playing: each one could be heard.
    [[nodiscard]] int gaps() const { return gaps_; }
    /// Current reserve in milliseconds.
    [[nodiscard]] double reserve_ms() const { return level_ms_; }

private:
    void refill();

    SDL_AudioStream* stream_ = nullptr;
    std::vector<std::int16_t> chime_;  // what is left to play, one channel
    int gaps_ = 0;
    double level_ms_ = 0;
    bool primed_ = false;
};

}  // namespace bdu2005
