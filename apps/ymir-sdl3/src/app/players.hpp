#pragma once

#include <ymir/core/types.hpp>

namespace app {

// Visionmir: how many players the app handles. Players 1 and 2 are on the Saturn's ports; with a multitap (6Player) on
// port 2, players 2 to 7 are on its six connectors.
inline constexpr uint32 kMaxPlayers = 7;

// The players on the console's ports, without a multitap
inline constexpr uint32 kDirectPlayers = 2;

} // namespace app
