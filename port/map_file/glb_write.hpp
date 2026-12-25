// A binary glTF file (.glb) put together: pictures, meshes in metres and y up, nodes, and the JSON lists a caller fills
// itself (skins, animations). For the map editor's export (map_export.hpp) and creatures' (creature_gltf.hpp). The
// game's units and axes go in; glTF's come out. Any thread.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "cJSON.h"
#include "map_models.hpp"

namespace port::map {

// The game's axes to glTF's: y and z the other way round, a half turn, so triangles keep their facing
std::array<float, 3> to_gltf(const std::array<float, 3> &v, float scale);
inline constexpr float kGltfMetres = 0.01F;

// For each vertex of a surface: the joints of its skin that move it and how much (glTF's JOINTS_0 and WEIGHTS_0)
struct VertexJoints {
    std::vector<std::array<std::uint16_t, 4>> joints;
    std::vector<std::array<float, 4>> weights;
};

class GlbWriter {
public:
    static constexpr int kFloat = 5126, kUshort = 5123, kUint = 5125; // glTF's component types

    GlbWriter();
    ~GlbWriter();
    GlbWriter(const GlbWriter &) = delete;
    GlbWriter &operator=(const GlbWriter &) = delete;

    // Its textures, in order: a surface's picture is the number of one
    void add_picture(const Picture &picture);
    // A node at the scene's top with the model's mesh (none when it has no triangles)
    void add_model(const Model &model);
    // A mesh of the surfaces, each a primitive; with `joints` (one for each surface) a skinned one. nullopt: no triangles.
    std::optional<std::size_t> add_mesh(const std::string &name, std::span<const Surface> surfaces,
                                        std::span<const VertexJoints> joints = {});
    // A node made by the caller, given to the file; returns its number. `top`: in the scene, not in another node.
    std::size_t add_node(cJSON *node, bool top);
    // Values for an accessor, which is returned
    std::size_t add_accessor(std::span<const float> values, const char *type, std::size_t count);
    std::size_t add_accessor(std::span<const std::uint16_t> values, const char *type, std::size_t count);
    // Accessor `index`'s JSON, to say more of it
    cJSON *accessor(std::size_t index) { return cJSON_GetArrayItem(accessors_, static_cast<int>(index)); }
    // A list at the JSON's top ("skins", "animations"), made the first time
    cJSON *list(const char *name);

    std::vector<std::uint8_t> finish();

private:
    std::size_t add_view(std::span<const std::uint8_t> bytes);
    std::size_t add_accessor_of(std::span<const std::uint8_t> bytes, int component, const char *type, std::size_t count);
    cJSON *add_surface(cJSON *primitives, const Surface &surface);
    std::size_t material(const Surface &surface);

    std::unique_ptr<cJSON, decltype(&cJSON_Delete)> root_;
    cJSON *scene_nodes_ = nullptr; // in root_
    cJSON *nodes_, *meshes_, *materials_, *textures_, *images_, *accessors_, *views_;
    std::vector<std::pair<cJSON *, std::string>> names_; // the lists above and list()'s, ours until finish()
    std::map<std::pair<std::string, int>, std::size_t> material_numbers_;
    std::vector<bool> has_clear_pixels_;
    std::vector<std::uint8_t> data_;
};

} // namespace port::map
