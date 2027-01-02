// A public room as the service lists it (coop_wire.hpp): its host's name, and a note of this game's own with the host's map
// and the room's rules, in the few characters the service passes on. Without the network: what comes back is another
// player's, and is checked here.
#pragma once

#include "coop_message.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace port::coop {

struct Listing {
    std::uint8_t map = 0; // below map_tags
    Rules rules;
    bool operator==(const Listing &) const = default;
};
std::string listing_note(const Listing &listing); // "MAP,ENEMY_HEALTH,LONGEST_WAIT,GO_TO_FRIEND", in numbers
std::optional<Listing> read_listing_note(std::string_view note);

// A player's name as the service takes one: letters, digits, spaces, _ and -, 1 to 16 of them; "Player" when it has none of them
std::string listed_name(std::string_view name);

} // namespace port::coop
// (coop_listing.hpp)
