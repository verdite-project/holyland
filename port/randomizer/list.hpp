// What a randomized save keeps: its options, and every number it changes in the map files. Pure.
//
// The block, little-endian: "HLR1", u16 number of changes, u8 shuffled pools (bits: ground, containers, creatures, shops,
// idol), u8 wands anywhere, u8 reward in tenths, 3 zeros, 24 bytes of seed, then 8 bytes a change: u32 map (high byte)
// and file offset, u16 the disc's item, u16 the new one; zeros up to the last 4 bytes, the FNV-1a of all before them.
#pragma once

#include "port/randomizer.h"
#include "shuffle.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace port::randomizer {

struct Change {
    std::uint8_t map;
    std::uint32_t offset;
    ItemId from, to;
    bool operator==(const Change &) const = default;
};

struct List {
    PortRandomizerOptions options{};
    std::vector<Change> changes;
};

using Block = std::span<std::uint8_t, PORT_RANDOMIZER_BLOCK_SIZE>;
using ConstBlock = std::span<const std::uint8_t, PORT_RANDOMIZER_BLOCK_SIZE>;

std::uint64_t seed_number(std::string_view text);

// The changes a placement makes to the map files (the shops' and the player's own items are not in them)
std::vector<Change> changes_of(const World &world, const Placement &placement);

// false: too many changes for the block, which is then all zeros
bool write_block(const List &list, Block out);
// nullopt: not a block, or damaged
std::optional<List> read_block(ConstBlock in);

// Puts a map's changes in its file; the number of them whose place did not hold the disc's item, left as they are
int apply(const List &list, int map, std::span<std::uint8_t> file);

} // namespace port::randomizer
