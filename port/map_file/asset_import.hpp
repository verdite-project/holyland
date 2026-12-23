// Objects, enemies and items of the disc's maps put into another map, with the models, collision and motions they need:
// read from the player's own disc, so a mod holds only which they are. Any thread, one at a time.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>

#include "map_changes.h"
#include "map_contents.hpp"
#include "map_json.hpp"

namespace port::map {

// The disc's files by name ("099.map", "param/obj.prm"), each read once
class DiscFiles {
public:
    using Read = std::function<Blob(const std::string &name)>; // empty: not there
    explicit DiscFiles(Read read) : read_(std::move(read)) {}
    explicit DiscFiles(MapReadDisc read); // (for mods.c, in C)

    const Blob &file(const std::string &name);
    const MapContents *map(int number); // nullptr: no such map

private:
    Read read_;
    std::map<std::string, Blob> files_;
    std::map<int, std::optional<MapContents>> maps_;
};

// Lets an enemy's kind be loaded into any of the game's five places for kinds. A map may give an enemy a place of its own
// (0 to 4), which one of another kind would wait for as long as the kind it was a copy of is there.
void use_any_place(std::span<std::uint8_t> enemy);

// The items that can lie in a map: its own, those its enemies drop and those its chests, graves and the like hold
std::set<int> lying_items(const MapFile &map, DiscFiles &disc);

// A copy of a record of map `number`'s list at the end of the same list of `to`, with what it is shown with. It has no
// scripts, no id and no rooms it alone is seen from, and is there from the start. What `to` has already is used again.
Problem import_record(DiscFiles &disc, MapContents &to, ListId list, int number, std::size_t index);
// The model a kind of item lies on the ground with: a mod's (item_model_file), or from whichever map of the disc has it
std::optional<TexturedModel> item_model(DiscFiles &disc, std::uint16_t kind);
// The file that a mod's item's is in, "item/i10000.lying": the model, then its textures
std::string item_model_file(int kind);
// The model item `item` lies on the ground with, from whichever map of the disc has it
Problem import_item_model(DiscFiles &disc, MapContents &to, int item);

} // namespace port::map
