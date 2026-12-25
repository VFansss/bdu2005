#pragma once

#include <filesystem>
#include <string>

namespace bomb2k5 {

/// "ULUS-10016" when the file is an image of that disc; empty for anything that is not a PSP disc.
std::string disc_id(const std::filesystem::path& iso);

/// True when `folder` holds the extracted disc.
bool has_game(const std::filesystem::path& folder);

/// Copies the content of the player's ISO into `folder`. On failure returns false and says why, for a person.
bool import_iso(const std::filesystem::path& iso, const std::filesystem::path& folder, std::string& error);

/// The first ISO of Smart Bomb directly inside `folder`, or an empty path.
std::filesystem::path find_iso(const std::filesystem::path& folder);

}  // namespace bomb2k5
