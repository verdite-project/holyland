// A creature's body from a mod's glTF made into the game's file (chr/cNNNN.chr): port/map_file/creature_gltf.hpp reads
// it, its like's file gives what it does not have (motions when it has no animations, the sound bank). Any thread.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "creatures.hpp"
#include "item_model_files.hpp"

namespace port::content {

// "" when done, else what is wrong with the body; *motions: its motions' names, in the game's order
std::string make_creature_file(std::span<const std::uint8_t> glb, const BodyOfCreature &body, const Archive &archive,
                               std::vector<std::string> *motions);

// The name of a creature's file: "chr/c0012.chr"
std::string creature_file_name(int number);

} // namespace port::content
