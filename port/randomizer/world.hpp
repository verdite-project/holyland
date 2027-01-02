// The world as the randomizer sees it: regions, what opens the ways between them, and every find. The rows are in
// world_data.inc, made from the disc by tools/randomizer/make_world_data.py; nothing here changes while the game runs.
#pragma once

#include <cstdint>
#include <span>

namespace port::randomizer {

using ItemId = std::uint16_t;
inline constexpr int kItemCount = 380; // (ITEM_COUNT, core/game.h)

enum class PartKind : std::uint8_t {
    Never,
    Item,   // value: an item the player has to have
    Spend,  // value: a row of spends, one item given up at one spot for good
    Region, // value: a region the player has to be able to stand in
};

struct Part {
    PartKind kind;
    std::uint16_t value;
};

// All of its parts are wanted. Need 0 has none
struct Need {
    std::uint16_t first_part, part_count;
};

struct Spend {
    ItemId item;
};

struct Way {
    std::uint16_t from, to, need;
};

enum class PlaceKind : std::uint8_t {
    Kept,      // holds what it always did, and the player can count on it
    Ground,    // lies in the open, or a script puts it there
    Chest,     // stays in its chest until taken
    Container, // falls out when the container breaks
    Creature,  // dropped by one creature
    Shop,
};

// A number that names an item in a map's file, `offset` bytes into it, little-endian: what a shuffled place changes.
// A shop's place has one, whose map is the shop's number
struct ItemNumber {
    std::uint16_t map;
    std::uint32_t offset;
};

struct Place {
    std::uint16_t need; // beyond standing in its region
    std::uint16_t region;
    ItemId item; // on the disc
    PlaceKind kind;
    std::uint16_t first_number, number_count;
};

// Where a map's file has the model and texture of an item kind (GameDefinition.model_file_number), one after the other,
// each starting with its size
struct ItemModel {
    std::uint16_t kind, map;
    std::uint32_t offset, size;
};

// A kind no map has, and the one seen in its place
struct StandIn {
    std::uint16_t kind, seen;
};

struct World {
    int region_count; // region 0 is where a new game starts
    int first_spot;   // regions from here on are places that can be reached from several others: nothing leads out of them
    int goal_need;
    std::span<const Part> parts;
    std::span<const Need> needs;
    std::span<const Spend> spends;
    std::span<const std::uint16_t> sinks; // needs that open nothing, and can use up an item the player needs elsewhere
    std::span<const Way> ways;
    std::span<const ItemNumber> numbers;
    std::span<const Place> places;
    std::span<const ItemId> starting_items;
    std::span<const ItemId> no_model; // items that have no model to lie in the world with
    std::span<const ItemId> single;   // items below the gear that the player can have only one of

    std::span<const Part> parts_of(int need) const { return parts.subspan(needs[need].first_part, needs[need].part_count); }
    std::span<const ItemNumber> numbers_of(const Place &place) const {
        return numbers.subspan(place.first_number, place.number_count);
    }
};

// King's Field IV's
const World &world();
std::span<const ItemModel> item_models(); // by map
std::span<const StandIn> stand_ins();

} // namespace port::randomizer
