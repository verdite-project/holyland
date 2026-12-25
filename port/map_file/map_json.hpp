// The fields of a map's records as JSON has them, for the mods' files: map_changes.cpp and custom_map.cpp. Any thread.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cJSON.h"
#include "map_file.hpp"

namespace port::map {

// What is wrong with a mod's file, for its maker; empty: nothing
using Problem = std::string;

std::optional<std::size_t> whole_number(const char *text);     // "12"
std::optional<std::size_t> whole_number(const cJSON *item);    // 12; at most 65535

// The number of a mod's item (or kind of creature) by its name, "<mod>/<name>"; -1: there is none
using ItemNumber = int (*)(const char *name);
// A mod's items and kinds of creature put by number where a map's JSON has their names: its "item"s and "params", and
// its enemies' "kind"s (creature_number may be null: then no kind may be a name)
Problem number_items(cJSON *json, ItemNumber item_number, ItemNumber creature_number);

// Sets a field if the list has one of that name
void set_if_there(MapFile &map, ListId list, std::size_t index, std::string_view name, double value);
// Sets the fields an object names, except those in `passed_over`: each has to be one that may be edited
Problem set_fields(MapFile &map, ListId list, std::size_t index, const cJSON *fields,
                   std::initializer_list<std::string_view> passed_over = {});
// A map object's script (its "behaviour": a .gd file's path in the mod's folder), port/include/port/verdot.h
struct ObjectBehaviour {
    std::size_t object;
    std::string script;
};
// The record's "behaviour", if it has one, put in `into`; only objects may have one
Problem take_behaviour(ListId list, std::size_t index, const cJSON *fields, std::vector<ObjectBehaviour> &into);

// "objects 12", for a problem's text
std::string name_of(ListId list, std::size_t index);

} // namespace port::map
