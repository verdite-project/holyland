// The party display over the game in a co-op room, as RML: each friend's name, health and, when there is something to say,
// its map, that it is down, or that nothing is heard from it. And the line of a player who has fallen. Pure: what to show
// comes from port/include/port/coop.h, where it goes from port/ui/res/kf4.rcss (#party, #fallen).
#pragma once

#include <span>
#include <string>

#include "port/coop.h"

namespace ui {

// One <friend> each
std::string party_rml(std::span<const PortCoopFriend> party);

// "Watching Guyra", and `next_button` (RML: the button that moves to the next friend) when there are `others`
std::string fallen_rml(PortCoopFall fall, const std::string &watched, bool others, const std::string &next_button);

} // namespace ui
