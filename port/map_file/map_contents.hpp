// A map's file (KF4.DAT's NNN.map) as all its parts, each one kept apart: what a new map is put together from, and how
// parts of one map get into another (asset_import.hpp). MapFile (map_file.hpp) knows what the lists' records mean; this
// knows where everything lies.
//
// In every map of the disc the parts lie in one order with nothing between them, so a map read and written again is the
// same byte for byte. No disc, no game state. Any thread.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace port::map {

using Blob = std::vector<std::uint8_t>;

// An object's or an item's model, with the textures that follow it
struct TexturedModel {
    Blob model, textures;
};

struct MapContents {
    static constexpr std::size_t kHeaderSize = 0x80, kSettingsSize = 0x1740, kLinksSize = 0x200, kItemTablesSize = 0x50;
    static constexpr std::size_t kTexturePackets = 8;

    // A map with nothing in it: settings that are all 0, no links to other maps, no models of items
    MapContents();

    static std::optional<MapContents> read(std::span<const std::uint8_t> file, std::string *error);
    // The file. The header's counts and offsets are made from what is here; the rest of the header is kept.
    Blob write() const;

    Blob header;      // kHeaderSize
    Blob settings;    // kSettingsSize: 32 fogs, 32 lights, the moving textures
    Blob rooms, flag_blocks, links, objects, enemies, items, item_tables;
    std::vector<Blob> room_models, room_collision;
    std::vector<TexturedModel> plain_models, jointed_models;
    std::vector<Blob> object_collision, motions;
    std::vector<TexturedModel> item_models;
    Blob script;
    std::array<Blob, kTexturePackets> texture_packets; // what is uploaded: without its 16 bytes of size
    Blob sound_bank;  // its two offsets from the start of the file made offsets from its own
};

} // namespace port::map
