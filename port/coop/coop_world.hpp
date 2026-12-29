// The lasting world the players of a room share: the save's regions that are the world's and the party's, not one
// player's (what each script, door, chest and person was left as, what lies where, the pack, the shops). Changes travel
// as runs of bytes. Nothing else of a player's game can be named by one, and what arrives is checked as a whole before
// any byte of the game changes. Pure; the caller's thread.
#pragma once

#include <deque>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace port::coop {

enum class RegionKind : std::uint8_t {
    state,         // any bytes: flags, counters, scripts' variables
    counts,        // how many of each thing: 0 to 99, sent as what was added or taken, so that two players' at once add up
    purse,         // one 32-bit amount of gold: 0 to purse_most, sent as what was added or taken
    dropped_items, // DroppedItemRecord: an item's number and where it lies
    trigger_items, // TriggerItemRecord: an item placed on a map's trigger
};

struct Region {
    std::span<std::uint8_t> bytes; // the game's own
    RegionKind kind = RegionKind::state;
};

inline constexpr std::size_t regions_most = 32;
inline constexpr std::size_t region_bytes_most = 0xFFFF;
inline constexpr int items_carried = 150; // ITEM_WEAPON_FIRST
inline constexpr int items_all = 380;     // ITEM_COUNT
inline constexpr int count_most = 99;
inline constexpr int purse_most = 999999; // GOLD_MAX

// Whether these bytes may stand in a region of that kind
bool region_valid(RegionKind kind, std::span<const std::uint8_t> bytes);

class SharedWorld {
public:
    // At most regions_most of at most region_bytes_most bytes, the same ones on every machine of a build
    explicit SharedWorld(std::vector<Region> regions);

    // What changed in the game since the last call (or accept, or forget_changes) as runs, at most `most` bytes of them,
    // the rest next time; empty: nothing did
    std::vector<std::uint8_t> changes(std::size_t most);
    // Everything, as the runs of several messages of at most `most` bytes: counts as they are, not as added
    std::vector<std::vector<std::uint8_t>> everything(std::size_t most) const;
    // Another machine's runs put into the game. False, with nothing changed, when they are malformed, name what is not
    // there, or would leave a region not valid. They are not changes of this machine's. `untaken`: what this machine has
    // told and the host has not taken yet; where they put a byte too, it stays, since the host will have it so after.
    bool accept(std::span<const std::uint8_t> runs, const std::deque<std::vector<std::uint8_t>> &untaken = {});
    // The game as it is now counts as told to everyone
    void forget_changes();

private:
    struct Run {
        std::size_t region = 0, offset = 0;
        bool added = false; // counts and the purse: to add; else to put
        std::span<const std::uint8_t> bytes;
    };
    static bool told_since(const std::vector<Run> &own, const Run &run, std::size_t at);
    std::optional<std::vector<Run>> read_runs(std::span<const std::uint8_t> bytes) const;

    std::vector<Region> regions_;
    std::vector<std::vector<std::uint8_t>> told_; // each region as the others know it
};

} // namespace port::coop
