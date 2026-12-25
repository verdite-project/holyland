// A binary glTF file (.glb) read as a map's geometry: what the map editor and Blender save. Every node with a mesh is
// a model named as the node, with its points where the node puts them, in the game's units and axes (centimetres, y
// down). Pictures are PNGs inside the file. Skins, animations and cameras are passed over. Any thread.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "map_models.hpp"

namespace port::map {

// A node without a mesh: a place that the file's maker named
struct Marker {
    std::string name;
    std::array<float, 3> position{}; // the game's axes, centimetres
};

struct Geometry {
    Models models; // each surface is named as its material
    std::vector<std::string> inside; // for each model, the named nodes it is in, outermost first: "/Lying/Blade/"
    std::vector<Marker> markers;
};

// nullopt with *error: what is wrong with the file, for the person who made it
std::optional<Geometry> read_glb(std::span<const std::uint8_t> file, std::string *error);

} // namespace port::map
