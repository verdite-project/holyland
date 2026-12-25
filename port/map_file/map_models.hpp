// A map's models and collision meshes as triangles, for the map editor's export: each model in its resting pose, in
// its own space (the file's units, y down).
#pragma once

#include <optional>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "map_file.hpp"
#include "map_textures.hpp"

namespace port::map {

struct Vertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 2> uv{};
    std::array<std::uint8_t, 4> colour{255, 255, 255, 255}; // what the texture is multiplied by
};

enum class Blending { none, mixed, added };

struct Surface {
    std::string name;    // a collision surface's ("floor"), "" for a model's
    int picture = -1;    // which of Models::pictures, -1 none
    Blending blending = Blending::none;
    bool metal = false;  // (read_glb: its maker says it is)
    std::optional<int> shine; // a creature's: which of the game's lights on it (creature_file.hpp's BodySurface), -1 none
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> triangles; // three indices each
};

struct Model {
    std::string name; // "room_3", "plain_0", "jointed_2", "room_collision_7", "object_collision_1"
    std::vector<Surface> surfaces;
};

struct Models {
    std::vector<Picture> pictures;
    std::vector<Model> models;
};

// All of the map's. A model that does not read right is left out. object_is_jointed: for each of the map's objects,
// whether its model is one of the jointed ones (its kind says, in param/obj.prm) rather than the plain ones.
Models map_models(const MapFile &map, const std::vector<bool> &object_is_jointed);

} // namespace port::map
