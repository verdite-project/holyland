// Triangles made into the game's models and collision meshes: the reverse of map_models.cpp. Positions are the file's
// units (centimetres, y down) in the model's own space. No disc, no globals. Any thread.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "map_contents.hpp"
#include "map_models.hpp"

namespace port::map {

struct ModelSurface {
    std::uint64_t tex0 = 0;
    Blending blending = Blending::none;
    std::span<const Vertex> vertices;
    std::span<const std::uint32_t> triangles; // three indices each
};

// How far from its middle a model may reach: its vertices are 16-bit
inline constexpr float kModelReach = 32000.0F;

// How long a triangle's edges may be. The game drops one with a corner too close to the eye or too far off the screen
// and cuts up only some of those, so a room's are small (nine in ten of the disc's are under 320). What is only seen
// from afar may have longer ones.
inline constexpr float kRoomEdge_cm = 300.0F, kFarEdge_cm = 4000.0F;

// A room's model (PosedModelFile, one part). Triangles with longer edges, or whose texture repeats more often than a
// vertex can say, are cut up. The surfaces' positions are within kModelReach. nullopt: more than kModelTriangles then.
inline constexpr std::size_t kModelTriangles = 150'000; // (a map's file has no room for more)
std::optional<Blob> write_model(std::span<const ModelSurface> surfaces, float longest_edge_cm);

enum class CollisionList { wall, floor, second_wall, barrier, hazard, water };

struct CollisionTriangle {
    std::array<std::array<float, 3>, 3> corners{};
    CollisionList list = CollisionList::floor;
    std::uint8_t kind = 0; // floors, walls: what it sounds like (0 to 7); a hazard: what it does; a barrier: its level
};

// The most points a mesh may have: the game moves them all into the PS2's scratchpad, which has room for 1008 and is
// used for more; 940 is the most of any map of the disc
inline constexpr std::size_t kCollisionPoints = 900;

// The triangles as one or more meshes (CollisionMesh), each of at most kCollisionPoints and of triangles near each
// other. Triangles without an area are left out.
std::vector<Blob> write_collision(std::span<const CollisionTriangle> triangles);

// Which list a triangle of a room belongs to when its maker does not say: what can be stood on, the steps up to it
// (a wall would hold the player back), what the player walks into, and what is above.
void sort_collision(std::span<CollisionTriangle> triangles);

} // namespace port::map
