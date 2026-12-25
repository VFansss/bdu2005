#pragma once

#include "sync_screen.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace bomb2k5 {

/// hell2k's native client of the relay, for the saves in `memstick`. Only on Windows: it uses its network and cryptography.
/// The known devices are in `data`. Nothing when there is no `relay`.
std::unique_ptr<SyncLink> make_sync_link(const std::filesystem::path& memstick, const std::filesystem::path& data, const std::string& relay);

/// Starts another copy of this program with the same command line and `more`, for when this one is about to end.
bool start_again(const std::wstring& more);

}  // namespace bomb2k5
