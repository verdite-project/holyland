// Triangles joined into strips, as the game's models and collision meshes have them. Which way round a triangle is
// does not matter to either. Any thread.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace port::map {

using Strip = std::vector<std::uint32_t>; // the points' numbers; every three in a row are a triangle

// Every triangle (three indices each) in exactly one strip of at most `longest` points. Triangles that name a point
// twice are left out.
std::vector<Strip> make_strips(std::span<const std::uint32_t> triangles, std::size_t longest);

} // namespace port::map
