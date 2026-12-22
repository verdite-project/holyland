// A map as files the map editor opens (third_party/verdot):
//   map.glb    its models and collision meshes, a node each, in metres and y up as glTF has it; nothing is placed
//   map.json   its lists as the game has them (centimetres, y down), what their fields are, and names for them
// They hold the game's own data: for the person whose disc it is, never in a mod.
//
// No disc and no files: bytes in, bytes out. Any thread.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "map_models.hpp"

namespace port::map {

// What the map's own file does not say, from the disc's tables
struct MapNames {
    int map = 0;
    std::string title;                         // "Palace of Oath Exterior"
    std::map<int, std::string> object_kinds;   // by param/obj.prm's record; a kind may have no name
    std::map<int, std::string> object_types;   // what it does: "Door", "Chest"; for those that only stand there, none
    std::map<int, std::string> enemy_kinds;    // by param/chr.prm's
    std::map<int, std::string> items;          // by item number: every item there is
    std::vector<int> lying_items;              // those the map has a model of, which can lie in it
    std::vector<bool> object_is_jointed;       // for each of the map's objects
};

// The models as a binary glTF file
std::vector<std::uint8_t> export_glb(const Models &models);
// The lists as JSON text. file: the map's bytes, whose fingerprint a mod's changes carry.
std::string export_json(const MapFile &map, std::span<const std::uint8_t> file, const MapNames &names);

// The kinds of item model the map has (item_nam.prm's model numbers)
std::vector<int> item_model_kinds(const MapFile &map);

// The SHA-256 of a map's file, as a mod's changes name it ("made_from")
std::string map_fingerprint(std::span<const std::uint8_t> file);

} // namespace port::map
