// (coop_owners.hpp)
#include "coop_owners.hpp"

#include <utility>

namespace port::coop {
namespace {

bool much_nearer(std::uint32_t a, std::uint32_t b) {
    return a * 100 < b * CreatureOwners::nearer_percent;
}

} // namespace

void CreatureOwners::heard(PeerId from, std::uint8_t map, std::uint8_t spawn, std::uint16_t distance, std::uint32_t now_ms) {
    if (from == 0 || map >= map_tags || spawn >= spawns_of_map)
        return;
    Entry &entry = entries_[map][spawn];
    const bool other_stands = entry.claimed_by != 0 && entry.claimed_by != from && now_ms - entry.heard_ms <= silence_ms;
    if (other_stands && std::pair(entry.distance, entry.claimed_by) < std::pair(distance, from))
        return;
    entry.claimed_by = from;
    entry.distance = distance;
    entry.heard_ms = now_ms;
}

void CreatureOwners::left(PeerId peer) {
    for (auto &map : entries_)
        for (Entry &entry : map)
            if (entry.claimed_by == peer)
                entry.claimed_by = 0;
}

void CreatureOwners::clear() {
    for (auto &map : entries_)
        map.fill({});
}

PeerId CreatureOwners::owner(PeerId self, std::uint8_t map, std::uint8_t spawn, std::uint16_t distance, std::uint32_t now_ms) {
    if (map >= map_tags || spawn >= spawns_of_map)
        return 0;
    Entry &entry = entries_[map][spawn];
    if (entry.claimed_by != 0 && now_ms - entry.heard_ms > silence_ms)
        entry.claimed_by = 0;
    if (entry.claimed_by == 0)
        entry.ours = true;
    else if (entry.ours)
        entry.ours = std::pair(distance, self) < std::pair(entry.distance, entry.claimed_by);
    else
        entry.ours = much_nearer(distance, entry.distance);
    return entry.ours ? 0 : entry.claimed_by;
}

} // namespace port::coop
