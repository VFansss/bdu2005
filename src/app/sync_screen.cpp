#include "sync_screen.hpp"

#include "kernel.hpp"

#include <algorithm>
#include <ctime>
#include <string_view>
#include <utility>

namespace bomb2k5 {
namespace {

namespace button = pspweb::pad;
using hell2k::HealthState;
using hell2k::SyncPhase;

constexpr std::size_t kLineLetters = 56;
constexpr float kItemX = 12, kItemY = 188, kItemWidth = 456, kItemHeight = 15, kItemStep = 17;
constexpr int kRepeatAfter = 24, kRepeatEvery = 6;  // vblanks

/// The letters of the screen are only ASCII, and names come from other devices.
std::string plain(std::string_view text, std::size_t limit) {
    std::string out;
    for (const char c : text) {
        const auto code = static_cast<unsigned char>(c);
        if (code >= 0x80 && code < 0xC0) continue;  // the rest of a letter already replaced
        out += code < 0x20 || code > 0x7E ? '-' : c;
        if (out.size() == limit) break;
    }
    return out;
}

/// `text` in lines, at most `limit` of them.
std::vector<std::string> wrapped(std::string text, std::size_t limit) {
    std::vector<std::string> lines;
    while (!text.empty() && lines.size() < limit) {
        std::size_t end = text.size();
        if (end > kLineLetters) {
            end = text.rfind(' ', kLineLetters);
            if (end == std::string::npos || end == 0) end = kLineLetters;
        }
        lines.push_back(text.substr(0, end));
        text.erase(0, end);
        text.erase(0, text.find_first_not_of(' '));
    }
    if (!text.empty()) lines.back() = lines.back().substr(0, kLineLetters - 4) + " ...";
    return lines;
}

std::string local_time(std::int64_t milliseconds) {
    if (milliseconds <= 0) return "";
    const auto seconds = static_cast<std::time_t>(milliseconds / 1000);
    const std::tm* when = std::localtime(&seconds);
    std::array<char, 32> text{};
    if (when == nullptr || std::strftime(text.data(), text.size(), "Saved %Y-%m-%d %H:%M", when) == 0) return "";
    return text.data();
}

/// The engine's words for the end of a connection, in words for the player.
std::string explain(const std::string& status) {
    constexpr std::string_view kClosed = "Session closed: ";
    if (!status.starts_with(kClosed)) return status;
    const std::string reason = status.substr(kClosed.size());
    if (reason == "not_found") return "No device is waiting with this code. Check it, or make a new one.";
    if (reason == "host_left") return "The other device left.";
    if (reason == "expired" || reason == "idle") return "Too much time has passed. Try again.";
    if (reason == "full") return "Another device is already connected with this code.";
    if (reason == "limit" || reason == "busy") return "The sync service is at its limit for now. Try again later.";
    if (reason == "version") return "The two devices have versions too different. Update both.";
    return "The connection ended (" + reason + ").";
}

SyncScreen::Card card(std::string title, const hell2k::SaveRecap& save, std::string empty) {
    SyncScreen::Card card{std::move(title), "", "", {}};
    if (const auto summary = summary_of(save)) {
        card.date = local_time(summary->saved_at);
        card.profiles = summary->profiles;
        for (auto& profile : card.profiles)
            if (profile) profile->name = plain(profile->name, 24);
    } else {
        card.empty = std::move(empty);
    }
    return card;
}

}  // namespace

std::optional<SaveSummary> summary_of(const hell2k::SaveRecap& save) {
    return save.valid ? SaveSummary::from_json(save.json) : std::nullopt;
}

std::string SyncScreen::View::text() const {
    std::string all = relay + '|' + big + '|' + caption + '|' + hint + (warning ? "!" : "") + (more_above ? "^" : "") + (more_below ? "v" : "");
    const auto add = [&](const Card& card) {
        all += '|' + card.title + '|' + card.date + '|' + card.empty;
        for (const auto& profile : card.profiles) {
            all += '|';
            if (!profile) continue;
            all += profile->name + (profile->special ? "*" : "");
            for (const int part : profile->parts) all += ' ' + std::to_string(part);
        }
    };
    add(here);
    if (there) add(*there);
    for (const auto& line : lines) all += '|' + line;
    for (const auto& item : items) all += (item.selected ? "|>" : "|") + item.label;
    return all;
}

SyncScreen::SyncScreen(SyncLink& link) : link_(link) {
    link_.look_for_relay();
    refresh();
}

void SyncScreen::ask(std::vector<std::string> lines, std::string yes, std::string no, bool connected, std::function<void()> act) {
    question_ = Question{std::move(lines), std::move(yes), std::move(no), connected, std::move(act)};
}

/// The question before the save on this computer is replaced.
std::vector<std::string> SyncScreen::before_replacing(const std::optional<SaveSummary>& with) const {
    const auto mine = summary_of(state_.local_save);
    const auto lost = mine && with ? losses(*mine, *with) : std::vector<std::string>{};
    if (lost.empty()) return {"Replace the save of this computer? Nothing is lost.", "A copy of the present one is kept."};
    std::string text = "You lose ";
    for (std::size_t i = 0; i < lost.size(); ++i) text += (i > 0 ? ", " : "") + plain(lost[i], 60);
    return wrapped(text + ".", 2);
}

std::vector<SyncScreen::Choice> SyncScreen::choices() {
    if (question_) {
        return {{question_->no, [this] { question_.reset(); }},
                {question_->yes, [this] {
                     const auto act = std::move(question_->act);
                     question_.reset();
                     act();
                 }}};
    }
    if (save_changed()) return {{"Start the game again with this save", [this] { closed_ = true; }}};
    const auto stop = [this] { link_.disconnect(); };
    std::vector<Choice> list;
    switch (state_.phase) {
        case SyncPhase::kConnecting:
        case SyncPhase::kWaitingCode:
        case SyncPhase::kWaitingPaired:
        case SyncPhase::kWaitingPeerApprove:
            return {{"Cancel", stop}};
        case SyncPhase::kVerifySas:
            return {{"Yes, the number is the same", [this] { link_.approve(); }}, {"No", [this] { link_.reject(); }}};
        case SyncPhase::kConnected: {
            const auto theirs = summary_of(state_.remote_save);
            const bool same = state_.local_save.valid && state_.local_save.sha256_hex == state_.remote_save.sha256_hex;
            if (theirs && !same && !state_.transfer_busy) {
                list.push_back({"Receive this save", [this, theirs] {
                                    if (!state_.local_save.valid) return link_.receive();
                                    ask(before_replacing(theirs), "Yes, replace it", "No, keep mine", true, [this] { link_.receive(); });
                                }});
            }
            list.push_back({"Disconnect", stop});
            return list;
        }
        case SyncPhase::kIdle: break;
    }
    if (state_.health == HealthState::kOnline) {
        const auto same_name = [&](const std::string& name) { return std::count_if(state_.paired_peers.begin(), state_.paired_peers.end(), [&](const auto& other) { return other.name == name; }); };
        for (const auto& peer : state_.paired_peers)
            list.push_back({"Connect to " + plain(peer.name, 32) + (same_name(peer.name) > 1 ? " (" + plain(peer.paired_at, 16) + ")" : ""), [this, id = peer.pair_id] { link_.connect(id); }, peer.pair_id});
        list.push_back({"New device: show a code here", [this] { link_.create_code(); }});
        list.push_back({"New device: write its code here", [this] { keyboard_.emplace("", 7, NameKeyboard::Kind::kCode); }});
    } else if (state_.health == HealthState::kOffline) {
        list.push_back({"Try again", [this] { link_.look_for_relay(); }});
    }
    if (state_.has_backup) {
        list.push_back({"Go back to the save before the last sync", [this] {
                            ask(before_replacing(summary_of(state_.backup_save)), "Yes, go back to it", "No, keep this one", false, [this] { link_.restore(); });
                        }});
    }
    list.push_back({"Back to the game", [this] { closed_ = true; }});
    return list;
}

/// What the screen says, from the state.
void SyncScreen::describe() {
    view_ = {};
    view_.relay = state_.health == HealthState::kOnline ? "Service online" : state_.health == HealthState::kOffline ? "Service not reachable" : "Looking for the service...";
    view_.here = card("This computer", state_.local_save, "No save here yet.");
    view_.hint = "Cross: choose   Circle: back";

    const std::string peer = plain(state_.peer_device, 26);
    if (question_) {
        view_.lines = question_->lines;
        view_.warning = true;
    }
    const auto say = [&](std::string text) { if (view_.lines.empty()) view_.lines = wrapped(plain(text, 200), 2); };
    if (save_changed()) {
        view_.warning = false;
        view_.lines.clear();
        say("Done. The game starts again to read the new save.");
    }
    switch (state_.phase) {
        case SyncPhase::kIdle:
            if (state_.status_is_error) {
                view_.warning = true;
                say(explain(state_.status));
            } else if (state_.health == HealthState::kOffline) {
                view_.warning = true;
                say("The sync needs the internet. The game does not.");
            } else {
                say(state_.status.starts_with("Session closed") ? explain(state_.status) : "Open Memory Card Sync on the other device too: the web page, the Android app or another computer.");
            }
            break;
        case SyncPhase::kConnecting: say("Connecting..."); break;
        case SyncPhase::kWaitingCode:
            view_.big = state_.short_code;
            view_.caption = "Code for the other device";
            say("Write this code on the other device, in Memory Card Sync, Add new device.");
            break;
        case SyncPhase::kWaitingPaired: say("Waiting for " + peer + ". Choose this computer there too."); break;
        case SyncPhase::kVerifySas:
            view_.big = state_.sas_code;
            view_.caption = peer;
            say("Does the other device show the same number?");
            break;
        case SyncPhase::kWaitingPeerApprove:
            view_.big = state_.sas_code;
            view_.caption = peer;
            say("Now confirm the number on the other device.");
            break;
        case SyncPhase::kConnected:
            view_.there = card(peer.empty() ? "Other device" : peer, state_.remote_save, state_.remote_meta_received ? "No save there yet." : "Reading its save...");
            if (state_.status_is_error) {
                view_.warning = true;
                say(state_.status);
            } else if (state_.transfer_busy) {
                say("Moving the save...");
            } else if (state_.local_save.valid && state_.local_save.sha256_hex == state_.remote_save.sha256_hex) {
                say("The two saves are the same.");
            } else {
                say("Receive that save here, or receive this one from the other device.");
            }
            break;
    }
}

void SyncScreen::refresh() {
    state_ = link_.snapshot();
    if (question_ && question_->connected && state_.phase != SyncPhase::kConnected) question_.reset();
    choices_ = choices();
    std::string place = std::to_string(static_cast<int>(state_.phase)) + (question_ ? "?" : "");
    for (const auto& choice : choices_) place += '|' + choice.label;
    if (place != place_) chosen_ = first_ = 0;
    place_ = std::move(place);
    chosen_ = std::min(chosen_, choices_.size() - 1);
    first_ = std::clamp(first_, chosen_ >= kRows ? chosen_ - kRows + 1 : 0, chosen_);

    describe();
    for (std::size_t i = first_; i < std::min(choices_.size(), first_ + kRows); ++i)
        view_.items.push_back({choices_[i].label, kItemX, kItemY + static_cast<float>(i - first_) * kItemStep, kItemWidth, kItemHeight, i == chosen_});
    view_.more_above = first_ > 0;
    view_.more_below = first_ + kRows < choices_.size();
    if (!choices_[chosen_].pair_id.empty()) view_.hint += "   Square: forget";
}

void SyncScreen::pick() {
    const auto act = choices_[chosen_].act;  // it may change the list
    act();
}

void SyncScreen::back() {
    if (keyboard_) keyboard_.reset();
    else if (question_) question_.reset();
    else if (save_changed() || state_.phase == SyncPhase::kIdle) closed_ = true;
    else if (state_.phase == SyncPhase::kVerifySas) link_.reject();
    else link_.disconnect();
}

void SyncScreen::update(const Pad& pad) {
    if (keyboard_) {
        keyboard_->update(pad);
        const auto answer = keyboard_->state();
        const std::string code = keyboard_->text();
        if (answer != NameKeyboard::State::kOpen) keyboard_.reset();
        if (answer == NameKeyboard::State::kDone) link_.join(code);
        before_ = ~0U;
        finger_before_ = true;
        return refresh();
    }
    refresh();  // first: a press must act on what the player sees, unless that has just gone
    unsigned now = pad.buttons;
    constexpr int kFar = 64;
    if (pad.y < 128 - kFar) now |= button::kUp;
    if (pad.y > 128 + kFar) now |= button::kDown;
    const unsigned pressed = now & ~before_;
    constexpr unsigned kDirections = button::kUp | button::kDown;
    held_ = (now & kDirections) != 0 && (now & kDirections) == (before_ & kDirections) ? held_ + 1 : 0;
    const bool repeat = held_ >= kRepeatAfter && (held_ - kRepeatAfter) % kRepeatEvery == 0;
    before_ = now;
    const unsigned go = pressed | (repeat ? now & kDirections : 0);
    if ((go & button::kUp) != 0) chosen_ = (chosen_ + choices_.size() - 1) % choices_.size();
    if ((go & button::kDown) != 0) chosen_ = (chosen_ + 1) % choices_.size();
    if ((pressed & button::kSquare) != 0 && !choices_[chosen_].pair_id.empty()) {
        ask({"Forget this device? To sync with it again you need a new code."}, "Yes, forget it", "No", false,
            [this, id = choices_[chosen_].pair_id] { link_.forget(id); });
    } else if ((pressed & button::kCross) != 0) {
        pick();
    } else if ((pressed & button::kCircle) != 0) {
        back();
    } else if (pad.finger && !finger_before_) {
        for (std::size_t i = 0; i < view_.items.size(); ++i) {
            const Item& item = view_.items[i];
            if (pad.finger_x < item.x || pad.finger_x >= item.x + item.w || pad.finger_y < item.y - 1 || pad.finger_y >= item.y + item.h + 1) continue;
            chosen_ = first_ + i;
            pick();
            break;
        }
        if (view_.more_above && pad.finger_y >= kItemY - 12 && pad.finger_y < kItemY - 1) --chosen_, first_ = std::min(first_, chosen_);
        else if (view_.more_below && pad.finger_y >= kItemY + kRows * kItemStep) chosen_ = std::min(choices_.size() - 1, first_ + kRows);
    }
    finger_before_ = pad.finger;
    refresh();
}

}  // namespace bomb2k5
