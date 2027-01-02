// Shuffles the finds of a world so that the game can always be finished, whatever the player does first. Pure: the same
// world, options and seed give the same placement on every computer.
#pragma once

#include "world.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace port::randomizer {

// What is shuffled. The places of a kind left out keep what the disc has there
struct Pools {
    bool ground = true;
    bool containers = true; // chests, and what breaks open
    bool creatures = true;
    bool shops = true;
    bool idol = false; // the Idol of Sorrow, which the player otherwise carries from the start

    bool has(PlaceKind kind) const;
};

struct Placement {
    std::vector<ItemId> items;    // what each place of World::places holds
    std::vector<ItemId> carried;  // what the player starts with
};

// The disc's own
Placement as_on_disc(const World &world);

// nullopt: none found in the tries it has (not seen with the game's own world; the caller says so and asks for another seed)
std::optional<Placement> shuffle(const World &world, const Pools &pools, std::uint64_t seed);

// Whether the ending can be reached at all
bool can_finish(const World &world, const Placement &placement);

// Whether it can still be reached however the player spends the items that several spots take (Keystones, Release Rocks,
// Strange Eggs)
bool never_stuck(const World &world, const Placement &placement);

// The places in the order the player can come to them: each step is what the steps before it open
std::vector<std::vector<int>> steps(const World &world, const Placement &placement);

} // namespace port::randomizer
