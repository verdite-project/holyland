// The lasting world the players of a room share: the save's regions that are the world's and the party's, not one
// player's (what each script, door, chest and person was left as, what lies where, the pack, the purse, the shops, what the
// party has learned). Changes travel as runs of bytes. Nothing else of a player's game can be named by one, and what arrives
// is checked as a whole before any byte of the game changes.
//
// Sums (counts and totals) are the host's to work out: a guest tells what it added or took, the host what there is then. Each
// guest puts its own changes that the host has not taken yet on top, so that it sees them at once, and all come to the same
// number whatever order they spent and found in. Pure; the caller's thread.
#pragma once

#include <deque>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace port::coop {

enum class RegionKind : std::uint8_t {
    state,         // any bytes: flags, counters, scripts' variables
    counts,        // sums of a byte, 0 to 99: how many of each thing
    dropped_items, // DroppedItemRecord: an item's number and where it lies
    trigger_items, // TriggerItemRecord: an item placed on a map's trigger
    totals,        // sums of four bytes, the lowest first, 0 to total_most
    spell_levels,  // 0 to 3 each
    gear,          // LevelRecord: what a weapon or a worn item was worn down and raised to
};

enum class Side { host, guest };

struct Region {
    std::span<std::uint8_t> bytes; // the game's own
    RegionKind kind = RegionKind::state;
};

inline constexpr std::size_t regions_most = 32;
inline constexpr std::size_t region_bytes_most = 0xFFFF;
inline constexpr int items_carried = 150; // ITEM_WEAPON_FIRST
inline constexpr int items_all = 380;     // ITEM_COUNT
inline constexpr int count_most = 99;
inline constexpr std::int32_t total_most = 999999; // the game's most experience, and gold

// Whether these bytes may stand in a region of that kind
bool region_valid(RegionKind kind, std::span<const std::uint8_t> bytes);

class SharedWorld {
public:
    // At most regions_most of at most region_bytes_most bytes, the same ones on every machine of a build
    SharedWorld(Side side, std::vector<Region> regions);

    // What changed in the game since the last call (or accept, or forget_changes) as runs, at most `most` bytes of them,
    // the rest next time; empty: nothing did
    std::vector<std::uint8_t> changes(std::size_t most);
    // The host: everything, as the runs of several messages of at most `most` bytes
    std::vector<std::vector<std::uint8_t>> everything(std::size_t most) const;
    // Another machine's runs put into the game. False, with nothing changed, when they are malformed, name what is not
    // there, are not the other side's to say, or would leave a region not valid. They are not changes of this machine's, but
    // for a guest's to the sums, which the host tells everyone the outcome of. `untaken`: what this guest has told and the
    // host has not taken yet; where they put a byte too, it stays, since the host will have it so after.
    bool accept(std::span<const std::uint8_t> runs, const std::deque<std::vector<std::uint8_t>> &untaken = {});
    // Of a guest's runs that were accepted, what the host passes on as it is: all but the sums
    std::vector<std::uint8_t> passed_on(std::span<const std::uint8_t> runs) const;
    // The game as it is now counts as told to everyone
    void forget_changes();

private:
    struct Run {
        std::size_t region = 0, offset = 0;
        bool added = false; // a guest's to a sum: to add; else to put
        std::span<const std::uint8_t> bytes;
    };
    struct Copies {
        std::vector<std::uint8_t> now, told;
    };
    static bool told_since(const std::vector<Run> &own, const Run &run, std::size_t at);
    void put_sum(const Run &run, const std::vector<Run> &own, Copies &copies) const;
    std::optional<std::vector<Run>> read_runs(std::span<const std::uint8_t> bytes) const;

    Side side_;
    std::vector<Region> regions_;
    std::vector<std::vector<std::uint8_t>> told_; // each region as the others know it
};

} // namespace port::coop
