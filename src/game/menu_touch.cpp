#include "menu_touch.hpp"

#include "kernel.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace bomb2k5 {
namespace {

namespace button = pspweb::pad;
using Place = GameState::Place;

// The hints at the bottom of the menus.
constexpr std::uint32_t kBack = 0x536E4DD3, kSelect = 0x45EAE5AC;
constexpr float kHintTop = 236, kHintLeft = 345, kHintMiddle = 185;

// The slider of the volume: its middle at 0, its width, and the rows where it is touched.
constexpr float kVolumeLeft = 153, kVolumeWidth = 173, kVolumeTop = 90, kVolumeBottom = 180, kVolumeStep = 0.06F;

constexpr int kPress = 4;         // vblanks: the game reads the buttons every second one
constexpr int kMenuRest = 4;
constexpr int kTravel = 32;       // the bomb turns for about half a second and does not listen meanwhile
constexpr std::size_t kMostWaiting = 3;
constexpr int kProfileWait = 15, kProfileTries = 20;
constexpr int kSpareSteps = 2;    // presses that the menu may miss before the entry counts as closed

// On the bomb: the module in the middle, between the arrows.
constexpr float kMiddleLeft = 125, kMiddleRight = 355, kMiddleTop = 70, kMiddleBottom = 205;
constexpr float kDrag = 36;       // pixels for one step

bool is_choice(const MenuEntry& entry) { return (entry.up | entry.down | entry.left | entry.right) != 0; }

/// The entry nearest to a point. The width of a text is not known: 170 pixels hold the longest, 60 those that stand
/// side by side, like YES and NO.
std::optional<MenuEntry> entry_at(const std::vector<MenuEntry>& entries, std::uint32_t selected, float x, float y) {
    constexpr float kBeside = 25, kAbove = 14;
    std::optional<MenuEntry> best;
    float nearest = kAbove;
    for (const MenuEntry& entry : entries) {
        if (!is_choice(entry) && entry.name != selected) continue;
        const bool beside_another = (entry.left | entry.right) != 0;
        const float width = beside_another ? 60 : 170;
        const float left = (entry.align & menu::kAlignRight) != 0 ? entry.x - width : (entry.align & menu::kAlignCentre) != 0 ? entry.x - width / 2 : entry.x;
        if (x < left - kBeside || x > left + width + kBeside) continue;
        const float away = std::abs(entry.y - y) + (beside_another ? std::abs(left + width / 2 - x) / 10 : 0);
        if (away < nearest) nearest = away, best = entry;
    }
    if (best && !best->open) best.reset();
    return best;
}

struct Way {
    std::uint32_t button = 0;  // the first to press; 0: there is no way
    int steps = 0;
};

/// The shortest way from one entry to another.
Way towards(const std::vector<MenuEntry>& entries, std::uint32_t from, std::uint32_t to) {
    std::vector<std::pair<std::uint32_t, Way>> seen{{from, {}}};
    for (std::size_t i = 0; i < seen.size(); ++i) {
        const auto [name, way] = seen[i];
        if (name == to) return way;
        const auto here = std::find_if(entries.begin(), entries.end(), [&](const MenuEntry& e) { return e.name == name; });
        if (here == entries.end()) continue;
        const std::pair<std::uint32_t, std::uint32_t> links[] = {{here->down, button::kDown}, {here->up, button::kUp}, {here->left, button::kLeft}, {here->right, button::kRight}};
        for (const auto& [next, pressed] : links) {
            if (next == 0 || std::any_of(seen.begin(), seen.end(), [&](const auto& s) { return s.first == next; })) continue;
            seen.push_back({next, {way.button != 0 ? way.button : pressed, way.steps + 1}});
        }
    }
    return {};
}

}  // namespace

std::string_view MenuTouch::name() const {
    switch (place_) {
        case Place::kMenu: return "Menu";
        case Place::kBomb: return "Bomb";
        case Place::kScene: return "Scene";
        default: return {};
    }
}

void MenuTouch::leave() {
    forget();
    asked_profile_ = false;
}

void MenuTouch::forget() {
    place_ = Place::kOther;
    waiting_.clear();
    button_ = 0;
    left_ = 0;
    goal_ = 0;
    choose_ = false;
    ours_ = false;
    volume_.reset();
}

void MenuTouch::apply(const psprecomp::GuestMemory& memory, Pad& pad) {
    const Place now = state_.update(memory);
    const std::uint32_t menu = now == Place::kMenu ? memory.load32(state_.menu()) : 0;
    if (now != place_ || menu != menu_) {  // the finger must come down again: it was for what is gone
        if (menu_ == menu::kProfileMenu) asked_profile_ = true;
        forget();
        place_ = now;
        menu_ = menu;
        profile_wait_ = 0;
        released_ = false;
        if (now == Place::kBomb || now == Place::kScene) asked_profile_ = false;
    }
    const bool down = pad.finger && !finger_;
    if (pad.finger) x_ = pad.finger_x, y_ = pad.finger_y;
    if (down) {
        from_x_ = x_, from_y_ = y_;
        ours_ = true;
        dragged_ = false;
    }
    if (place_ == Place::kMenu) in_menu(memory, pad);
    if (place_ == Place::kBomb) on_bomb(pad);
    finger_ = pad.finger;
    press(pad);
}

void MenuTouch::in_menu(const psprecomp::GuestMemory& memory, Pad& pad) {
    if (menu_is_fading(memory, state_.menu())) return;  // a tap waits for the menu
    const auto entries = read_menu(memory, state_.menu());
    const std::uint32_t selected = selected_entry(memory, state_.menu());
    const auto has = [&](std::uint32_t name) { return std::any_of(entries.begin(), entries.end(), [&](const MenuEntry& e) { return e.name == name; }); };
    const bool lifted = ours_ && !pad.finger;
    if (ours_) {
        const auto entry = entry_at(entries, selected, x_, y_);
        if (pad.finger || goal_ == 0) {
            const std::uint32_t goal = entry ? entry->name : 0;
            if (goal != goal_) tries_ = towards(entries, selected, goal).steps + kSpareSteps;
            goal_ = goal;
        }
    }
    if (menu_ == menu::kVolumeMenu) on_volume(memory, pad);
    if (menu_ == menu::kProfileMenu && !asked_profile_) {
        // The player who touches or presses something chooses alone. At the beginning the menu does not listen: again and again.
        released_ = released_ || pad.buttons == 0;
        if (ours_ || (released_ && pad.buttons != 0) || profile_wait_ > kProfileTries * kProfileWait) {
            asked_profile_ = true;
        } else if (const std::uint32_t only = only_profile(memory); only != 0 && ++profile_wait_ % kProfileWait == 0) {
            goal_ = only;
            choose_ = true;
            tries_ = towards(entries, selected, only).steps + kSpareSteps;
        }
    }
    if (lifted) ours_ = false;
    if (lifted && goal_ != 0) {
        choose_ = true;
    } else if (lifted) {
        const bool choices = std::any_of(entries.begin(), entries.end(), is_choice);
        if (y_ > kHintTop && x_ > kHintLeft && has(kBack)) waiting_ = {button::kTriangle};
        else if (y_ > kHintTop && x_ > kHintMiddle && x_ < kHintLeft && has(kSelect)) waiting_ = {button::kCross};
        else if (!choices && !has(kBack)) waiting_ = {button::kStart};
        else if (!choices && menu_ != menu::kVolumeMenu) waiting_ = {button::kCross};
    }
    if (goal_ == 0 || left_ > 0) return;
    if (selected == goal_) {
        if (!choose_) return;
        waiting_ = {button::kCross};
        goal_ = 0;
        choose_ = false;
        return;
    }
    const Way way = towards(entries, selected, goal_);
    if (way.button != 0 && tries_-- > 0) waiting_ = {way.button};
    else if (!pad.finger) goal_ = 0, choose_ = false;
}

void MenuTouch::on_volume(const psprecomp::GuestMemory& memory, const Pad& pad) {
    if (ours_ && pad.finger && from_y_ > kVolumeTop && from_y_ < kVolumeBottom) volume_ = std::clamp((x_ - kVolumeLeft) / kVolumeWidth, 0.0F, 1.0F);
    if (!volume_ || left_ > 0) return;
    const float now = std::bit_cast<float>(memory.load32(state_.menu() + menu::kVolume));
    if (std::abs(*volume_ - now) > kVolumeStep) waiting_ = {*volume_ < now ? button::kLeft : button::kRight};
    else if (!pad.finger) volume_.reset();
}

void MenuTouch::on_bomb(const Pad& pad) {
    const auto add = [&](std::uint32_t what) { if (waiting_.size() < kMostWaiting) waiting_.push_back(what); };
    if (!ours_) return;
    if (pad.finger) {
        // The bomb follows the finger, so the player goes the other way.
        const float x = x_ - from_x_;
        const float y = y_ - from_y_;
        if (std::max(std::abs(x), std::abs(y)) < kDrag) return;
        add(std::abs(x) > std::abs(y) ? (x < 0 ? button::kRight : button::kLeft) : (y < 0 ? button::kDown : button::kUp));
        from_x_ = x_, from_y_ = y_;
        dragged_ = true;
    } else if (!dragged_) {
        if (from_x_ < kMiddleLeft) add(button::kLeft);
        else if (from_x_ > kMiddleRight) add(button::kRight);
        else if (from_y_ < kMiddleTop) add(button::kUp);
        else if (from_y_ > kMiddleBottom) add(button::kDown);
        else add(button::kCross);
    }
    if (!pad.finger) ours_ = false;
}

void MenuTouch::press(Pad& pad) {
    if (left_ == 0 && !waiting_.empty()) {
        button_ = waiting_.front();
        waiting_.pop_front();
        left_ = kPress + (place_ == Place::kBomb ? kTravel : kMenuRest);
    }
    if (left_ == 0) return;
    const int rest = place_ == Place::kBomb ? kTravel : kMenuRest;
    if (left_ > rest) pad.buttons |= button_;
    --left_;
}

}  // namespace bomb2k5
