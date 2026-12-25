// What is inside a save, and Memory Card Sync on the screen, without a window or a network. With a folder as argument
// it also writes the pictures (PPM).
#include "overlay.hpp"
#include "save_summary.hpp"
#include "settings.hpp"
#include "sync_screen.hpp"
#ifdef _WIN32
#include "sync_link.hpp"
#endif

#include "kernel.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace button = pspweb::pad;
using bomb2k5::SaveSummary;
using hell2k::SyncPhase;
int failures = 0;

void check(bool ok, const std::string& what) {
    if (ok) return;
    ++failures;
    std::cerr << "[FAIL] " << what << '\n';
}

using Values = std::map<std::string, std::uint32_t>;

/// A save as docs/SAVEDATA.md describes it, made without the game.
std::vector<std::uint8_t> make_save(const std::vector<std::pair<std::string, Values>>& profiles) {
    std::vector<std::uint8_t> save(6932);
    const auto put = [&](std::size_t at, std::uint32_t value) { for (std::size_t i = 0; i < 4; ++i) save[at + i] = static_cast<std::uint8_t>(value >> (8 * i)); };
    for (std::size_t i = 0; i < 3; ++i) {
        const std::size_t at = 20 + i * 0x900;
        const std::string name = i < profiles.size() ? profiles[i].first : "_emptyslot";
        std::copy(name.begin(), name.end(), save.begin() + static_cast<std::ptrdiff_t>(at));
        std::size_t place = at + 0x100;
        if (i < profiles.size()) {
            for (const auto& [key, value] : profiles[i].second) {
                std::uint32_t hash = 0;
                for (const char c : key) hash = hash * 0x183 + static_cast<std::uint8_t>(c);
                put(place, hash);
                put(place + 4, value);
                place += 8;
            }
        }
    }
    const auto sum = bomb2k5::md5(std::span(save).subspan(20));
    const std::string mark = "CORE";
    std::copy(mark.begin(), mark.end(), save.begin());
    std::copy(sum.begin(), sum.end(), save.begin() + 4);
    return save;
}

Values new_profile() {
    Values values{{"_arcade_easy", 1}};
    const auto number = [](int i) { return std::string(1, static_cast<char>('0' + i / 10)) + static_cast<char>('0' + i % 10); };
    const std::uint32_t minutes[] = {10, 10, 10, 15, 15, 20, 20, 25, 25, 25};
    for (int i = 1; i <= 10; ++i) values["hiscore_story" + number(i)] = 1000, values["hiscore_challenge" + number(i)] = minutes[i - 1] * 60000;
    for (const auto* level : {"easy", "medium", "hard", "extreme"}) values[std::string("hiscore_arcade") + level] = 1000;
    for (int i = 1; i <= 11; ++i) values["hiscore_special" + number(i)] = i <= 3 ? 1000 : 30 * 60000;
    return values;
}

hell2k::SaveRecap recap(const std::vector<std::uint8_t>& save, const std::string& sha) {
    auto summary = SaveSummary::read(save, 1766690000000);
    summary->sha256 = sha;
    hell2k::SaveRecap out;
    out.valid = true;
    out.sha256_hex = sha;
    out.json = summary->json();
    return out;
}

/// Answers in place of the network, and remembers what was asked.
struct FakeLink final : bomb2k5::SyncLink {
    hell2k::MemoryCardSnapshot state;
    std::string asked;
    [[nodiscard]] hell2k::MemoryCardSnapshot snapshot() const override { return state; }
    void look_for_relay() override { asked += "look "; }
    void create_code() override { asked += "create "; }
    void join(const std::string& code) override { asked += "join:" + code + ' '; }
    void connect(const std::string& id) override { asked += "connect:" + id + ' '; }
    void forget(const std::string& id) override { asked += "forget:" + id + ' '; }
    void approve() override { asked += "approve "; }
    void reject() override { asked += "reject "; }
    void receive() override { asked += "receive "; }
    void restore() override { asked += "restore "; }
    void disconnect() override { asked += "disconnect "; }
    std::string take() { return std::exchange(asked, ""); }
};

}  // namespace

int main(int argc, char** argv) {
    // ---- the save ----
    const std::string text = "message digest";
    std::string digest;
    for (const auto byte : bomb2k5::md5(std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()))) {
        constexpr std::string_view kHex = "0123456789abcdef";
        digest += kHex[byte >> 4];
        digest += kHex[byte & 15];
    }
    check(digest == "f96b697d7cb7938d525a2f31aaf161d0", "MD5 of RFC 1321");

    Values half = new_profile();
    for (const auto* bomb : {"_story02", "_story03", "_story04", "_story05"}) half[bomb] = 1;
    half["hiscore_story01"] = 4321;
    half["_arcade_medium"] = 1;
    const auto fresh = make_save({{"ANN", new_profile()}});
    const auto played = make_save({{"ANN", half}, {"BOB", new_profile()}});
    const auto summary = SaveSummary::read(played, 1766690000000);
    check(summary && summary->profiles[0] && summary->profiles[0]->name == "ANN" && summary->profiles[0]->parts == std::array{4, 4, 2, 1}, "progress of a profile");
    check(summary && summary->profiles[1] && summary->profiles[1]->parts == std::array{0, 0, 1, 0} && !summary->profiles[2], "a new one, and a free place");
    auto damaged = played;
    damaged[3000] ^= 1;
    check(!SaveSummary::read(damaged, 0) && !SaveSummary::read(std::span(played).first(6000), 0) && !SaveSummary::read({}, 0), "damaged saves are refused");

    const auto again = SaveSummary::from_json(summary->json());
    check(again && again->json() == summary->json() && summary->json().find("\"2025-12-25T19:13:20Z\"") != std::string::npos, "the summary survives the trip");
    const auto strange = SaveSummary::from_json(R"({"x":[1,{"y":"]}"}],"updatedAt":"2026-12-25T10:20:30.123Z","profiles":[null,{"name":"A\u00e9\"","story":99,"arcade":-3,"records":"7","special":true},5,{"name":"four"}]})");
    check(strange && !strange->profiles[0] && strange->profiles[1]->name == "A?\"" && strange->profiles[1]->parts == std::array{10, 0, 0, 0} && strange->profiles[1]->special && !strange->profiles[2], "nothing from outside is taken for granted");
    for (const auto* wrong : {"", "{", "[]", "{\"profiles\":[{\"name\":\"", "{\"a\":[[[[[[[[[[[[1]]]]]]]]]]]]}", "{\"profiles\":[{]}"})
        check(!SaveSummary::from_json(wrong), std::string("refused: ") + wrong);
    const auto start = SaveSummary::read(fresh, 0);
    check(bomb2k5::losses(*start, *summary).empty(), "progress loses nothing");
    check(bomb2k5::losses(*summary, *start) == std::vector<std::string>{"4 story of ANN", "4 challenges of ANN", "1 arcade of ANN", "1 records of ANN", "profile BOB"}, "what would be lost");

    // ---- the screen ----
    FakeLink link;
    bomb2k5::SyncScreen screen(link);
    bomb2k5::Overlay overlay;
    const bomb2k5::Settings settings{};
    const std::string folder = argc > 1 ? argv[1] : "";
    const auto look = [&](const std::string& name) {
        check(overlay.update({settings, 1, 1, 60, 100, false, std::nullopt, screen.keyboard(), &screen.view()}) && overlay.picture() != nullptr, name + " is drawn");
        for (const auto& line : screen.view().lines) check(line.size() <= 57, "too long: " + line);
        if (folder.empty()) return;
        std::ofstream out(folder + '/' + name + ".ppm", std::ios::binary);
        out << "P6\n480 272\n255\n";
        for (std::size_t i = 0; i < overlay.picture()->size(); i += 4) out.write(reinterpret_cast<const char*>(overlay.picture()->data() + i), 3);
    };
    const auto tap = [&](unsigned which) {
        screen.update({.buttons = which});
        screen.update({});
    };
    const auto item = [&](const std::string& label) {
        return std::any_of(screen.view().items.begin(), screen.view().items.end(), [&](const auto& i) { return i.label.starts_with(label); });
    };
    const auto choose = [&](const std::string& label) {
        for (int i = 0; i < 20; ++i) {
            for (const auto& one : screen.view().items) if (one.selected && one.label.starts_with(label)) return tap(button::kCross);
            tap(button::kDown);
        }
        check(false, "no choice " + label);
    };

    screen.update({.buttons = button::kCross});
    check(link.take() == "look " && !screen.closed(), "the button that opened it does nothing");
    screen.update({});
    look("looking");
    check(!item("New device"), "no codes without the service");
    link.state.health = hell2k::HealthState::kOffline;
    screen.update({});
    choose("Try again");
    check(link.take() == "look ", "looks again");
    look("offline");
    link.state.health = hell2k::HealthState::kOnline;
    link.state.local_save = recap(played, "aa");
    link.state.paired_peers = {{"id1", "Phone", "k", ""}, {"id2", "Caf\xC3\xA9 PC", "k", ""}, {"id3", "Tablet", "k", ""}};
    link.state.has_backup = true;
    link.state.backup_save = recap(fresh, "bb");
    screen.update({});
    look("start");
    check(screen.view().more_below && item("Connect to Caf- PC"), "more choices than places");
    link.state.paired_peers[2] = {"id3", "Phone", "k", "2026-12-25 20:07"};
    screen.update({});
    check(item("Connect to Phone (2026-12-25 20:07)"), "two devices with one name");
    choose("Connect to Caf");
    check(link.take() == "connect:id2 ", "a known device");
    tap(button::kSquare);
    choose("No");
    tap(button::kSquare);
    choose("Yes, forget it");
    check(link.take() == "forget:id1 ", "forgotten after a question");
    choose("Go back to the save");
    check(screen.view().warning && screen.view().lines[0].find("4 story of ANN") != std::string::npos, "says what is lost");
    look("restore");
    tap(button::kCross);
    check(link.take().empty(), "the first answer keeps things as they are");

    choose("New device: write");
    check(screen.keyboard() != nullptr, "the keyboard opens");
    look("keyboard");
    for (const char c : std::string("k7m4qp")) screen.keyboard()->type(c);
    screen.update({});
    tap(button::kStart);
    check(link.take() == "join:K7M4QP " && screen.keyboard() == nullptr, "the code goes to the relay");
    choose("New device: show");
    check(link.take() == "create ", "a new code");
    link.state.phase = SyncPhase::kWaitingCode;
    link.state.short_code = "K7M-4QP";
    screen.update({});
    look("code");
    screen.back();
    check(link.take() == "disconnect " && !screen.closed(), "back leaves the connection first");
    link.state.phase = SyncPhase::kVerifySas;
    link.state.sas_code = "0412";
    link.state.peer_device = "Phone";
    screen.update({});
    look("number");
    choose("Yes, the number");
    check(link.take() == "approve ", "the same number");
    choose("No");
    check(link.take() == "reject ", "another number");
    link.state.phase = SyncPhase::kConnected;
    link.state.remote_meta_received = true;
    link.state.remote_save = recap(fresh, "bb");
    screen.update({});
    look("connected");
    choose("Receive");
    look("replace");
    check(link.take().empty(), "asks before replacing");
    link.state.phase = SyncPhase::kIdle;
    screen.update({});
    check(!item("Yes, replace"), "the question goes away with the other device");
    link.state.phase = SyncPhase::kConnected;
    screen.update({});
    choose("Receive");
    choose("Yes, replace");
    check(link.take() == "receive ", "received after the question");
    link.state.remote_save = link.state.local_save;
    screen.update({});
    check(!item("Receive") && screen.view().lines[0] == "The two saves are the same.", "nothing to receive");
    link.state.saves_received_count = 1;
    screen.update({});
    look("done");
    check(!screen.closed(), "the player sees it");
    for (const auto& one : screen.view().items) {  // with a finger
        screen.update({.finger = true, .finger_x = one.x + 20, .finger_y = one.y + 5});
        break;
    }
    check(screen.closed() && screen.save_changed(), "then the game starts again");
    link.state = {};
    link.state.status = "Session closed: not_found";
    link.state.status_is_error = true;
    bomb2k5::SyncScreen other(link);
    check(other.view().lines[0].starts_with("No device is waiting"), "errors in words");
    other.update({});
    other.update({.buttons = button::kCircle});
    check(other.closed() && !other.save_changed(), "and back to the game");

#ifdef _WIN32
    // hell2k's engine with our names. Nothing here goes on the network.
    std::string error;
    check(hell2k::native_e2ee_self_test(error), "cryptography: " + error);
    const auto place = std::filesystem::temp_directory_path() / "bomb2k5-test-sync";
    std::filesystem::remove_all(place);
    const auto save_folder = place / "ms0" / "PSP" / "SAVEDATA" / "ULUS10016";
    std::filesystem::create_directories(save_folder);
    const auto store = [](const std::filesystem::path& file, const std::vector<std::uint8_t>& bytes) {
        std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    };
    store(save_folder / "BOMBSAVE.BIN", fresh);
    store(save_folder / "BOMBSAVE.BIN.bak", played);
    check(bomb2k5::make_sync_link(place / "ms0", place, "") == nullptr, "no relay, no sync");
    {
        const auto real = bomb2k5::make_sync_link(place / "ms0", place, "http://127.0.0.1:9");
        const auto mine = bomb2k5::summary_of(real->snapshot().local_save);
        check(mine && mine->profiles[0]->name == "ANN" && mine->sha256.size() == 64 && real->snapshot().has_backup, "reads the save and its copy");
        real->restore();
        const auto now = bomb2k5::summary_of(real->snapshot().local_save);
        check(now && now->profiles[1] && real->snapshot().saves_received_count == 1, "goes back to the copy");
    }
    std::filesystem::remove_all(place);
#endif
    return failures == 0 ? 0 : 1;
}
