#pragma once

#include "input_script.hpp"

namespace bdu2k5::android {

/// Sends std::cout and std::cerr to the system log: adb logcat -s bdu2k5
void log_to_system();

/// What the fingers hold on the buttons drawn by GameActivity.
[[nodiscard]] Pad touch();
/// The player held MENU: back to the launcher.
[[nodiscard]] bool exit_requested();
/// While there is one, the buttons on the screen are hidden.
void set_gamepad(bool connected);

}  // namespace bdu2k5::android
