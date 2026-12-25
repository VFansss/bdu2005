#pragma once

#include "input_script.hpp"
#include "name_keyboard.hpp"
#include "save_summary.hpp"

#include "memory_card_sync.hpp"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace bomb2k5 {

/// What the screen asks of hell2k's MemoryCardController, so that the tests can answer in its place.
class SyncLink {
public:
    SyncLink() = default;
    virtual ~SyncLink() = default;
    SyncLink(const SyncLink&) = delete;
    SyncLink& operator=(const SyncLink&) = delete;

    [[nodiscard]] virtual hell2k::MemoryCardSnapshot snapshot() const = 0;
    virtual void look_for_relay() = 0;
    virtual void create_code() = 0;
    virtual void join(const std::string& code) = 0;
    virtual void connect(const std::string& pair_id) = 0;
    virtual void forget(const std::string& pair_id) = 0;
    virtual void approve() = 0;
    virtual void reject() = 0;
    virtual void receive() = 0;
    virtual void restore() = 0;
    virtual void disconnect() = 0;
};

/// Memory Card Sync on the screen, for a gamepad alone, the mouse or a finger. Only its behaviour, its texts and its
/// places: Overlay draws it. The game must stand still while it is open, and start again if `save_changed`.
class SyncScreen {
public:
    static constexpr std::size_t kRows = 4;  // choices visible together

    struct Item {
        std::string label;
        float x, y, w, h;  // in pixels of 480x272
        bool selected;
    };
    struct Card {
        std::string title;
        std::string date;
        std::string empty;  // instead of the profiles
        std::array<std::optional<SaveSummary::Profile>, 3> profiles;
    };
    struct View {
        std::string relay;
        Card here;
        std::optional<Card> there;
        std::string big;                 // a code to show large, where the other card would be
        std::string caption;             // above it
        std::vector<std::string> lines;  // what is happening
        bool warning = false;
        std::vector<Item> items;
        bool more_above = false, more_below = false;
        std::string hint;
        [[nodiscard]] std::string text() const;  // all of it: when it changes, the picture does too
    };

    /// `link` must outlive the screen.
    explicit SyncScreen(SyncLink& link);

    /// Once per frame. What is held at the start is ignored until it is released.
    void update(const Pad& pad);
    void back();
    [[nodiscard]] bool closed() const { return closed_; }
    /// The save on the disk is another one now.
    [[nodiscard]] bool save_changed() const { return state_.saves_received_count > 0; }
    [[nodiscard]] const View& view() const { return view_; }
    /// Open while the player writes the code of the other device.
    [[nodiscard]] NameKeyboard* keyboard() { return keyboard_ ? &*keyboard_ : nullptr; }

private:
    struct Choice {
        std::string label;
        std::function<void()> act;
        std::string pair_id = {};  // a device that can be forgotten
    };
    struct Question {
        std::vector<std::string> lines;
        std::string yes, no;
        bool connected;  // it makes sense only while the other device is there
        std::function<void()> act;
    };

    void refresh();
    void describe();
    std::vector<Choice> choices();
    void pick();
    void ask(std::vector<std::string> lines, std::string yes, std::string no, bool connected, std::function<void()> act);
    [[nodiscard]] std::vector<std::string> before_replacing(const std::optional<SaveSummary>& with) const;

    SyncLink& link_;
    hell2k::MemoryCardSnapshot state_;
    std::vector<Choice> choices_;
    std::optional<Question> question_;
    std::optional<NameKeyboard> keyboard_;
    View view_;
    std::size_t chosen_ = 0;
    std::size_t first_ = 0;
    std::string place_;  // which list of choices it is: another one starts from the top
    bool closed_ = false;
    unsigned before_ = ~0U;
    bool finger_before_ = true;
    int held_ = 0;
};

/// The save as the screen shows it, or nothing.
std::optional<SaveSummary> summary_of(const hell2k::SaveRecap& save);

}  // namespace bomb2k5
