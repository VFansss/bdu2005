#pragma once

#include "movie_decoder.hpp"

#include <memory>
#include <string>

namespace bomb2k5 {

/// The H.264 decoder of the operating system. Null where there is none, or none that this program knows: the game
/// then skips its movies.
std::shared_ptr<pspweb::MovieDecoder> make_system_movie_decoder();

#ifdef __ANDROID__
/// Why the last movie was skipped, once; empty when none was. A phone has no console to read.
std::string take_movie_problem();
#endif

}  // namespace bomb2k5
