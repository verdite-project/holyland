// A binary glTF file (.glb) opened: its JSON, its data and every read of them checked, for the readers of maps' and items'
// geometry (gltf_read.hpp) and of creatures (creature_gltf.hpp). glTF's axes and units to the game's are here too. Any
// thread.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "cJSON.h"
#include "map_textures.hpp"

namespace port::map {

// What is wrong with the file, for the person who made it. Thrown by GltfFile and by its readers, and caught by them.
struct GltfWrong : std::runtime_error {
    using std::runtime_error::runtime_error;
};

using GltfMatrix = std::array<double, 16>; // by columns, as glTF has them
inline constexpr GltfMatrix kGltfStill = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

GltfMatrix operator*(const GltfMatrix &a, const GltfMatrix &b);
double determinant(const GltfMatrix &m);
GltfMatrix inverse(const GltfMatrix &m); // a matrix with no inverse: kGltfStill

const cJSON *json_get(const cJSON *object, const char *name);
// A whole number from 0 up, or `otherwise`
std::size_t json_number(const cJSON *object, const char *name, std::size_t otherwise);
// N numbers, or `otherwise` when there are not N; throws when one is not a number
template <std::size_t N> std::array<double, N> json_numbers(const cJSON *object, const char *name, std::array<double, N> otherwise);
std::string json_text(const cJSON *object, const char *name); // "" when there is none

// A node's own matrix: its "matrix", or its translation, rotation and scale
GltfMatrix node_matrix(const cJSON *node);

// glTF's axes and metres to the game's (centimetres, y and z the other way round: a half turn about x)
constexpr double kGltfCentimetres = 100;
std::array<float, 3> to_game(double x, double y, double z, double scale);
// The game multiplies colours as the numbers stand; glTF's are linear light
std::uint8_t game_colour(double linear);

class GltfFile {
public:
    explicit GltfFile(std::span<const std::uint8_t> glb); // throws GltfWrong

    const cJSON *root() const { return root_.get(); }
    // Entry `index` of a top-level list ("nodes", "accessors"); throws when it is not there
    const cJSON *item(const char *list, std::size_t index) const;
    std::span<const std::uint8_t> view(std::size_t index, std::size_t *stride = nullptr) const;
    // An accessor's values, `width` for each; whole numbers stand for 0 to 1 when it says so
    std::vector<double> values(std::size_t accessor, std::size_t *width) const;
    // Its images (PNG), in order
    std::vector<Picture> pictures() const;

private:
    std::unique_ptr<cJSON, decltype(&cJSON_Delete)> root_;
    std::span<const std::uint8_t> data_;
};

} // namespace port::map
