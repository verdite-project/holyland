// Which machine runs each creature. The game's creatures know one player, so each is run by the machine of the player it
// is nearest to, whose game it then fights as it always has; the others show it where that machine says it is. Every
// machine decides by itself from the same rule and what the others last said. Pure.
#pragma once

#include "coop_message.hpp"

#include <array>
#include <cstdint>

namespace port::coop {

using PeerId = std::uint64_t; // 0: this machine

class CreatureOwners {
public:
    // A machine that said nothing of a creature for this long no longer runs it
    static constexpr std::uint32_t silence_ms = 700;
    // A creature changes hands only when another player is nearer by this much (hundredths), so that it does not go back
    // and forth between two at its sides
    static constexpr std::uint32_t nearer_percent = 70;

    // Peer `from` runs `spawn` of `map`, at this distance from its player
    void heard(PeerId from, std::uint8_t map, std::uint8_t spawn, std::uint16_t distance, std::uint32_t now_ms);
    void left(PeerId peer);
    void clear();
    // Whose it is now, given how near this machine's player is. This machine takes one nobody runs, or whose player is
    // much further off; of two that both run it the nearer keeps it, then the lower number (`self`: this machine's).
    PeerId owner(PeerId self, std::uint8_t map, std::uint8_t spawn, std::uint16_t distance, std::uint32_t now_ms);

private:
    struct Entry {
        PeerId claimed_by = 0; // the best claim of another's, 0: none
        std::uint32_t heard_ms = 0;
        std::uint16_t distance = 0;
        bool ours = false;
    };
    std::array<std::array<Entry, spawns_of_map>, map_tags> entries_{};
};

} // namespace port::coop
