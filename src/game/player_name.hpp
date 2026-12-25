#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace psprecomp {
class Runtime;
}

namespace bomb2k5 {

/// The PSP has a keyboard of the system, which the game opens to name a new profile. Here each platform shows its
/// own. Everything is called from the thread that runs the game.
struct NameRequest {
    std::string text;       // already there, or empty: then kDefaultName is what comes out without typing
    std::size_t limit = 0;  // the longest name the game accepts
};

/// The name of who does not choose one.
constexpr std::string_view kDefaultName = "Player";

/// Letters, digits and signs that the game's fonts can write.
[[nodiscard]] constexpr bool can_write(char letter) { return letter >= ' ' && letter <= '~'; }

/// False, as at the start: nobody is asked, and the keyboard closes at once with the name it was given.
void let_player_type(bool on);

/// What the game is waiting for, while it waits.
[[nodiscard]] std::optional<NameRequest> name_request();

/// The answer: spaces around it, unknown signs and what exceeds the limit are removed, and nothing at all becomes
/// kDefaultName. Without a value the player gave up, and the game goes back.
void answer_name(const std::optional<std::string>& name);

void install_player_name(psprecomp::Runtime& rt);

}  // namespace bomb2k5
