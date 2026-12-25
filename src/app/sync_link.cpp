#include "sync_link.hpp"

#include <span>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace bomb2k5 {
namespace {

std::optional<hell2k::SaveRecap> read_save(const std::uint8_t* data, std::size_t size, std::int64_t saved_at) {
    auto summary = SaveSummary::read(std::span(data, size), saved_at);
    if (!summary) return std::nullopt;
    summary->sha256 = hell2k::sha256_hex(data, size);
    hell2k::SaveRecap save;
    save.valid = true;
    save.size = size;
    save.sha256_hex = summary->sha256;
    save.json = summary->json();
    return save;
}

class Controller final : public SyncLink {
public:
    Controller(const std::filesystem::path& memstick, const std::filesystem::path& data, const std::string& relay) {
        hell2k::MemoryCardGame game;
        game.name = "bomb2k5";
        game.save_folder = kSaveFolder;
        game.save_file = kSaveFile;
        game.read = read_save;
        card_.configure(memstick, data, relay, game);
    }
    [[nodiscard]] hell2k::MemoryCardSnapshot snapshot() const override { return card_.snapshot(); }
    void look_for_relay() override {
        card_.refresh_local();  // the game may have saved since the last time
        card_.check_health_async();
    }
    void create_code() override { card_.start_create_code(); }
    void join(const std::string& code) override { card_.start_join_code(code); }
    void connect(const std::string& pair_id) override { card_.start_paired_connect(pair_id); }
    void forget(const std::string& pair_id) override { card_.forget_peer(pair_id); }
    void approve() override { card_.approve_pairing(); }
    void reject() override { card_.reject_pairing(); }
    void receive() override { card_.request_save(); }
    void restore() override {
        std::string error;  // also in the state
        (void)card_.restore_backup(error);
    }
    void disconnect() override {
        card_.clear_error();
        card_.disconnect();
    }

private:
    hell2k::MemoryCardController card_;
};

}  // namespace

std::unique_ptr<SyncLink> make_sync_link(const std::filesystem::path& memstick, const std::filesystem::path& data, const std::string& relay) {
    if (relay.empty()) return nullptr;
    return std::make_unique<Controller>(memstick, data, relay);
}

bool start_again(const std::wstring& more) {
    std::wstring command = GetCommandLineW() + more;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

}  // namespace bomb2k5
