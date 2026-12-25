#pragma once

#include "movie_decoder.hpp"

#include <memory>

namespace bomb2k5 {

/// The H.264 decoder of the operating system. Null where there is none, or none that this program knows: the game
/// then skips its movies.
std::shared_ptr<pspweb::MovieDecoder> make_system_movie_decoder();

}  // namespace bomb2k5
