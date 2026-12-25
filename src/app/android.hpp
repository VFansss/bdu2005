#pragma once

#include "board_touch.hpp"
#include "input_script.hpp"
#include "player_name.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace bomb2k5::android {

/// Sends std::cout and std::cerr to the system log: adb logcat -s bomb2k5
void log_to_system();

/// What the fingers hold on the buttons drawn by GameActivity.
[[nodiscard]] Pad touch();
/// The player held MENU: back to the launcher.
[[nodiscard]] bool exit_requested();
/// The player used real buttons: those on the screen hide until the next touch.
void physical_input();
/// The minigame being played, empty for none: it decides which buttons the screen shows. The text must be a constant.
void set_minigame(std::string_view name);
/// The stick that a finger on the picture is moving, to draw it.
void set_finger_stick(const std::optional<FingerStick>& stick);
/// The text at the top of the screen, empty for none.
void set_speed(const std::string& text);

/// Call it at every frame while the game waits for a name: the first time it opens the window of Android. A value is the
/// answer, for answer_name; the inner one is missing when the player gave up.
[[nodiscard]] std::optional<std::optional<std::string>> ask_name(const NameRequest& request);

}  // namespace bomb2k5::android
