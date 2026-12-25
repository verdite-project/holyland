// The files the game has of an item's model, made from a mod's: port/map_file/item_model.hpp makes what is in them, this
// knows their names, and which the game needs of which item. Any thread.
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "content.hpp"

namespace port::content {

struct Archive {
    std::function<Bytes(const std::string &name)> read; // empty: not there
    std::function<bool(const std::string &name, const Bytes &data)> add;
};

// "" when done, else what is wrong with the model
std::string make_item_model_files(std::span<const std::uint8_t> glb, const ModelOfItem &model, const Archive &archive);

} // namespace port::content
