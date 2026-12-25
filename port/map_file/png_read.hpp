// A PNG file read as a Picture. Any thread.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "map_textures.hpp"

namespace port::map {

// nullopt with *error: not a PNG, damaged, larger than 4096 a side, or interlaced (which is not read)
std::optional<Picture> read_png(std::span<const std::uint8_t> file, std::string *error);

} // namespace port::map
