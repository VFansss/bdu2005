#pragma once

#include <cstdint>
#include <string_view>

namespace psprecomp {
struct AllegrexContext;
class Runtime;
}

namespace bomb2k5 {

/// Adds what Smart Bomb needs and hell2k's host lacks. Call it after Kernel::install, which it overrides.
void install_smart_bomb(psprecomp::Runtime& rt);

/// Runs one system call of the game. Use it instead of Runtime::invoke_import: it also follows the
/// asynchronous reads, which the host reports as finished again and again.
void call_system(psprecomp::Runtime& rt, std::string_view library, std::uint32_t nid, psprecomp::AllegrexContext& ctx);

/// True once after the game has asked for a picture of a movie file.
bool take_movie_picture();

}  // namespace bomb2k5
