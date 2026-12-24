#pragma once

#include "psprecomp/guest_memory.hpp"

#include <cstddef>
#include <cstdint>

namespace bdu2005 {

/// Up, up, down, down, left, right, left, right, Circle, Cross, as in hell2k.
class KonamiCode {
public:
    /// Call once per frame with the buttons held. True at the press that completes the code.
    bool feed(std::uint32_t buttons, bool in_menu);

private:
    std::uint32_t before_ = 0;
    std::size_t next_ = 0;
};

/// Finds out whether the player is at the title screen or in the menus: their music is playing.
class MenuDetector {
public:
    bool in_menu(const psprecomp::GuestMemory& memory);

private:
    std::uint32_t music_ = 0;  // where the game keeps it, once found
};

}  // namespace bdu2005
