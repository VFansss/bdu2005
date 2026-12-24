#pragma once

namespace psprecomp {
class Runtime;
}

namespace bdu2005 {

/// Adds what Smart Bomb needs and hell2k's host lacks. Call it after Kernel::install, which it overrides.
void install_smart_bomb(psprecomp::Runtime& rt);

}  // namespace bdu2005
