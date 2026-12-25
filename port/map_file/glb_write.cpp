#include "glb_write.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

// libchdr's miniz, declared as it is built (cmake/libchdr.cmake)
#define MINIZ_NO_STDIO
#define MINIZ_NO_ARCHIVE_APIS
#include "deps/miniz-3.1.2/miniz.h"

namespace port::map {
namespace {

std::string text_of(const cJSON *json) {
    const std::unique_ptr<char, decltype(&cJSON_free)> text(cJSON_PrintUnformatted(json), cJSON_free);
    return text ? std::string(text.get()) : std::string();
}

cJSON *add_to(cJSON *array, cJSON *item) {
    cJSON_AddItemToArray(array, item);
    return item;
}

void add_text(cJSON *object, std::string_view name, const std::string &text) {
    cJSON_AddStringToObject(object, std::string(name).c_str(), text.c_str());
}

void add_number(cJSON *object, const char *name, std::size_t value) {
    cJSON_AddNumberToObject(object, name, static_cast<double>(value));
}

std::size_t last(const cJSON *array) { return static_cast<std::size_t>(cJSON_GetArraySize(array)) - 1; }

// The game multiplies texture by colour as the numbers stand; glTF's colours are linear light
std::uint16_t linear_light(std::uint8_t colour) {
    const double c = colour / 255.0;
    const double linear = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    return static_cast<std::uint16_t>(std::lround(linear * 65535));
}

void add_bounds(cJSON *accessor, const std::vector<float> &positions) {
    std::array<double, 3> low, high;
    low.fill(std::numeric_limits<double>::max());
    high.fill(std::numeric_limits<double>::lowest());
    for (std::size_t i = 0; i < positions.size(); i++) {
        low[i % 3] = std::min<double>(low[i % 3], positions[i]);
        high[i % 3] = std::max<double>(high[i % 3], positions[i]);
    }
    cJSON_AddItemToObject(accessor, "min", cJSON_CreateDoubleArray(low.data(), 3));
    cJSON_AddItemToObject(accessor, "max", cJSON_CreateDoubleArray(high.data(), 3));
}

template <typename T> std::span<const std::uint8_t> bytes_of(std::span<const T> values) {
    return {reinterpret_cast<const std::uint8_t *>(values.data()), values.size() * sizeof(T)};
}

} // namespace

std::array<float, 3> to_gltf(const std::array<float, 3> &v, float scale) { return {v[0] * scale, -v[1] * scale, -v[2] * scale}; }

GlbWriter::GlbWriter() : root_(cJSON_CreateObject(), cJSON_Delete) {
    cJSON *asset = cJSON_AddObjectToObject(root_.get(), "asset");
    add_text(asset, "version", "2.0");
    add_text(asset, "copyright", "Game data from the player's own disc: not to be shared");
    cJSON *used = cJSON_AddArrayToObject(root_.get(), "extensionsUsed");
    add_to(used, cJSON_CreateString("KHR_materials_unlit"));
    cJSON *scene = add_to(cJSON_AddArrayToObject(root_.get(), "scenes"), cJSON_CreateObject());
    add_number(root_.get(), "scene", 0);
    scene_nodes_ = cJSON_AddArrayToObject(scene, "nodes");
    for (auto &[array, name] : {std::pair{&nodes_, "nodes"}, std::pair{&meshes_, "meshes"}, std::pair{&materials_, "materials"},
                                std::pair{&textures_, "textures"}, std::pair{&images_, "images"},
                                std::pair{&accessors_, "accessors"}, std::pair{&views_, "bufferViews"}}) {
        *array = cJSON_CreateArray();
        names_.emplace_back(*array, name);
    }
}

GlbWriter::~GlbWriter() {
    for (const auto &[array, name] : names_) { // (those finish() did not give away)
        cJSON_Delete(array);
    }
}

cJSON *GlbWriter::list(const char *name) {
    for (const auto &[array, named] : names_) {
        if (named == name) {
            return array;
        }
    }
    names_.emplace_back(cJSON_CreateArray(), name);
    return names_.back().first;
}

void GlbWriter::add_picture(const Picture &picture) {
    std::size_t size = 0;
    const std::unique_ptr<void, decltype(&mz_free)> png(
        tdefl_write_image_to_png_file_in_memory_ex(picture.rgba.data(), static_cast<int>(picture.width),
                                                   static_cast<int>(picture.height), 4, &size, 6, MZ_FALSE),
        mz_free);
    const auto *bytes = static_cast<const std::uint8_t *>(png.get());
    cJSON *image = add_to(images_, cJSON_CreateObject());
    add_number(image, "bufferView", add_view({bytes, png ? size : 0}));
    add_text(image, "mimeType", "image/png");
    cJSON *texture = add_to(textures_, cJSON_CreateObject());
    add_number(texture, "source", last(images_));
    bool clear = false;
    for (std::size_t i = 3; i < picture.rgba.size(); i += 4) {
        clear = clear || picture.rgba[i] < 128;
    }
    has_clear_pixels_.push_back(clear);
}

void GlbWriter::add_model(const Model &model) {
    cJSON *node = cJSON_CreateObject();
    add_text(node, "name", model.name);
    if (const auto mesh = add_mesh(model.name, model.surfaces)) {
        add_number(node, "mesh", *mesh);
    }
    add_node(node, true);
}

std::optional<std::size_t> GlbWriter::add_mesh(const std::string &name, std::span<const Surface> surfaces,
                                               std::span<const VertexJoints> joints) {
    cJSON *mesh = cJSON_CreateObject();
    add_text(mesh, "name", name);
    cJSON *primitives = cJSON_AddArrayToObject(mesh, "primitives");
    for (std::size_t i = 0; i < surfaces.size(); i++) {
        const Surface &surface = surfaces[i];
        if (surface.triangles.empty()) {
            continue;
        }
        cJSON *primitive = add_surface(primitives, surface);
        if (i < joints.size()) {
            const VertexJoints &skin = joints[i];
            std::vector<std::uint16_t> numbers;
            std::vector<float> weights;
            for (std::size_t v = 0; v < surface.vertices.size(); v++) {
                numbers.insert(numbers.end(), skin.joints[v].begin(), skin.joints[v].end());
                weights.insert(weights.end(), skin.weights[v].begin(), skin.weights[v].end());
            }
            cJSON *attributes = cJSON_GetObjectItemCaseSensitive(primitive, "attributes");
            add_number(attributes, "JOINTS_0", add_accessor(std::span<const std::uint16_t>(numbers), "VEC4", surface.vertices.size()));
            add_number(attributes, "WEIGHTS_0", add_accessor(std::span<const float>(weights), "VEC4", surface.vertices.size()));
        }
    }
    if (cJSON_GetArraySize(primitives) == 0) { // (glTF has no empty mesh)
        cJSON_Delete(mesh);
        return std::nullopt;
    }
    add_to(meshes_, mesh);
    return last(meshes_);
}

std::size_t GlbWriter::add_node(cJSON *node, bool top) {
    add_to(nodes_, node);
    if (top) {
        add_to(scene_nodes_, cJSON_CreateNumber(static_cast<double>(last(nodes_))));
    }
    return last(nodes_);
}

std::size_t GlbWriter::add_accessor(std::span<const float> values, const char *type, std::size_t count) {
    return add_accessor_of(bytes_of(values), kFloat, type, count);
}

std::size_t GlbWriter::add_accessor(std::span<const std::uint16_t> values, const char *type, std::size_t count) {
    return add_accessor_of(bytes_of(values), kUshort, type, count);
}

std::vector<std::uint8_t> GlbWriter::finish() {
    cJSON *buffer = add_to(cJSON_AddArrayToObject(root_.get(), "buffers"), cJSON_CreateObject());
    add_number(buffer, "byteLength", data_.size());
    for (const auto &[array, name] : std::exchange(names_, {})) {
        if (cJSON_GetArraySize(array) > 0) {
            cJSON_AddItemToObject(root_.get(), name.c_str(), array);
        } else {
            cJSON_Delete(array);
        }
    }
    std::string json = text_of(root_.get());
    json.resize((json.size() + 3) / 4 * 4, ' ');

    std::vector<std::uint8_t> out;
    const auto put32 = [&out](std::uint32_t word) {
        for (int shift = 0; shift < 32; shift += 8) {
            out.push_back(static_cast<std::uint8_t>(word >> shift));
        }
    };
    constexpr std::uint32_t kMagic = 0x46546C67, kJsonChunk = 0x4E4F534A, kDataChunk = 0x004E4942;
    const std::size_t size = 12 + 8 + json.size() + 8 + data_.size();
    for (const std::uint32_t word : {kMagic, 2U, static_cast<std::uint32_t>(size), static_cast<std::uint32_t>(json.size()), kJsonChunk}) {
        put32(word);
    }
    out.insert(out.end(), json.begin(), json.end());
    put32(static_cast<std::uint32_t>(data_.size()));
    put32(kDataChunk);
    out.insert(out.end(), data_.begin(), data_.end());
    return out;
}

std::size_t GlbWriter::add_view(std::span<const std::uint8_t> bytes) {
    cJSON *view = add_to(views_, cJSON_CreateObject());
    add_number(view, "buffer", 0);
    add_number(view, "byteOffset", data_.size());
    add_number(view, "byteLength", bytes.size());
    data_.insert(data_.end(), bytes.begin(), bytes.end());
    data_.resize((data_.size() + 3) / 4 * 4);
    return last(views_);
}

std::size_t GlbWriter::add_accessor_of(std::span<const std::uint8_t> bytes, int component, const char *type, std::size_t count) {
    const std::size_t view = add_view(bytes);
    cJSON *accessor = add_to(accessors_, cJSON_CreateObject());
    add_number(accessor, "bufferView", view);
    cJSON_AddNumberToObject(accessor, "componentType", component);
    add_number(accessor, "count", count);
    add_text(accessor, "type", type);
    return last(accessors_);
}

cJSON *GlbWriter::add_surface(cJSON *primitives, const Surface &surface) {
    std::vector<float> positions, normals, uvs;
    std::vector<std::uint16_t> colours;
    for (const Vertex &vertex : surface.vertices) {
        const auto position = to_gltf(vertex.position, kGltfMetres), normal = to_gltf(vertex.normal, 1);
        positions.insert(positions.end(), position.begin(), position.end());
        normals.insert(normals.end(), normal.begin(), normal.end());
        uvs.insert(uvs.end(), vertex.uv.begin(), vertex.uv.end());
        colours.insert(colours.end(), {linear_light(vertex.colour[0]), linear_light(vertex.colour[1]),
                                       linear_light(vertex.colour[2]), static_cast<std::uint16_t>(vertex.colour[3] * 257)});
    }
    const std::size_t count = surface.vertices.size();
    cJSON *primitive = add_to(primitives, cJSON_CreateObject());
    cJSON *attributes = cJSON_AddObjectToObject(primitive, "attributes");
    add_number(attributes, "POSITION", add_accessor(std::span<const float>(positions), "VEC3", count));
    add_bounds(cJSON_GetArrayItem(accessors_, cJSON_GetArraySize(accessors_) - 1), positions);
    if (surface.name.empty()) { // (a collision mesh has only its points)
        add_number(attributes, "NORMAL", add_accessor(std::span<const float>(normals), "VEC3", count));
        add_number(attributes, "TEXCOORD_0", add_accessor(std::span<const float>(uvs), "VEC2", count));
        add_number(attributes, "COLOR_0", add_accessor(std::span<const std::uint16_t>(colours), "VEC4", count));
        cJSON_AddTrueToObject(cJSON_GetArrayItem(accessors_, cJSON_GetArraySize(accessors_) - 1), "normalized");
    }
    add_number(primitive, "indices", add_accessor_of(bytes_of(std::span<const std::uint32_t>(surface.triangles)), kUint, "SCALAR",
                                                     surface.triangles.size()));
    add_number(primitive, "material", material(surface));
    return primitive;
}

// Named for what glTF cannot say of it: "added" light, or which collision list ("collision_floor")
std::size_t GlbWriter::material(const Surface &surface) {
    const bool cut_out = surface.picture >= 0 && has_clear_pixels_[static_cast<std::size_t>(surface.picture)];
    const std::string look = !surface.name.empty()                  ? "collision_" + surface.name
                             : surface.blending == Blending::added ? "added"
                             : surface.blending == Blending::mixed ? "mixed"
                             : cut_out                             ? "cutout"
                                                                   : "solid";
    const std::string key = surface.shine && *surface.shine >= 0 ? look + "_shine" + std::to_string(*surface.shine) : look;
    const auto [found, fresh] = material_numbers_.try_emplace({key, surface.picture}, material_numbers_.size());
    if (!fresh) {
        return found->second;
    }
    cJSON *out = add_to(materials_, cJSON_CreateObject());
    add_text(out, "name", surface.name.empty() ? key + "_" + std::to_string(found->second) : look);
    if (surface.shine) { // (glTF has no word for it: Blender keeps extras as the material's custom properties)
        cJSON_AddNumberToObject(cJSON_AddObjectToObject(out, "extras"), "shine", *surface.shine);
    }
    cJSON_AddTrueToObject(out, "doubleSided"); // (the PS2 draws both sides of everything)
    cJSON_AddObjectToObject(cJSON_AddObjectToObject(out, "extensions"), "KHR_materials_unlit");
    if (look == "cutout") {
        add_text(out, "alphaMode", "MASK");
    } else if (look != "solid") {
        add_text(out, "alphaMode", "BLEND");
    }
    cJSON *shading = cJSON_AddObjectToObject(out, "pbrMetallicRoughness");
    if (surface.picture >= 0) {
        add_number(cJSON_AddObjectToObject(shading, "baseColorTexture"), "index", static_cast<std::size_t>(surface.picture));
    }
    return found->second;
}

} // namespace port::map
