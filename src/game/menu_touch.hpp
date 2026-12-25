#pragma once

#include "game_state.hpp"
#include "input_script.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>

namespace bomb2k5 {

/// The finger outside the puzzles: in the menus and on the bomb where the player chooses a module. Like DirectTouch,
/// it only presses the buttons of the PSP.
///
/// Menus: the entry under the finger is selected and follows it, and lifting the finger chooses it. The rows are 13
/// pixels high, so the player can correct before lifting. BACK and SELECT at the bottom work too. Where there is
/// nothing to choose, a tap goes on. The volume follows the finger.
/// When the game asks for a profile and there is only one, it is chosen without any touch: at the start and after
/// every game, not when the player came back from the main menu, where one may want another.
/// Bomb: a tap in the middle opens the module, one on a side goes that way, and the bomb can be dragged.
class MenuTouch {
public:
    /// Once per vblank, while no puzzle is on the screen.
    void apply(const psprecomp::GuestMemory& memory, Pad& pad);
    /// A puzzle has the screen: forget what was touched, and that the profile was chosen.
    void leave();
    /// "Menu", "Bomb", "Scene" or empty, for the buttons on the screen: see config/controls.json.
    [[nodiscard]] std::string_view name() const;

private:
    void forget();
    void in_menu(const psprecomp::GuestMemory& memory, Pad& pad);
    void on_volume(const psprecomp::GuestMemory& memory, const Pad& pad);
    void on_bomb(const Pad& pad);
    void press(Pad& pad);

    GameState state_;
    GameState::Place place_ = GameState::Place::kOther;
    std::uint32_t menu_ = 0;    // the name of the menu that was touched
    std::uint32_t goal_ = 0;    // the entry under the finger
    int tries_ = 0;             // presses left to reach it
    bool choose_ = false;       // the finger was lifted on it
    std::deque<std::uint32_t> waiting_;  // buttons for the next presses
    std::uint32_t button_ = 0;  // pressed now
    int left_ = 0;              // vblanks of this press and of the rest after it
    bool asked_profile_ = false;  // SELECT PROFILE was already open since the last game, or the player answered
    bool released_ = false;     // no button was pressed for a moment since it opened: the one that led there does not count
    int profile_wait_ = 0;      // vblanks since it opened
    bool finger_ = false;       // in the previous vblank
    bool ours_ = false;         // the finger came down in this place
    std::optional<float> volume_;  // where the finger wants it
    bool dragged_ = false;
    float x_ = 0, y_ = 0;       // where it is, or was
    float from_x_ = 0, from_y_ = 0;
};

}  // namespace bomb2k5
