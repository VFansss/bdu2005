#pragma once

#include "input_script.hpp"

#include <string>
#include <string_view>

namespace bdu2k5::android {

/// Sends std::cout and std::cerr to the system log: adb logcat -s bdu2k5
void log_to_system();

/// What the fingers hold on the buttons drawn by GameActivity.
[[nodiscard]] Pad touch();
/// The player held MENU: back to the launcher.
[[nodiscard]] bool exit_requested();
/// The player used real buttons: those on the screen hide until the next touch.
void physical_input();
/// The minigame being played, empty for none: it decides which buttons the screen shows. The text must be a constant.
void set_minigame(std::string_view name);
/// The text at the top of the screen, empty for none.
void set_speed(const std::string& text);

}  // namespace bdu2k5::android
