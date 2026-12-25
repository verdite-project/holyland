#include "gltf_read.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>

#include "cJSON.h"
#include "gltf_file.hpp"
#include "little_endian.hpp"
#include "png_read.hpp"

namespace port::map {
namespace {

using Matrix = GltfMatrix;
using Wrong = GltfWrong;

constexpr std::size_t kMostDepth = 64;
constexpr double kCentimetres = kGltfCentimetres;
constexpr const GltfMatrix &kStill = kGltfStill;

const cJSON *get(const cJSON *object, const char *name) { return json_get(object, name); }
std::size_t number(const cJSON *object, const char *name, std::size_t otherwise) { return json_number(object, name, otherwise); }
template <std::size_t N> std::array<double, N> numbers(const cJSON *object, const char *name, std::array<double, N> otherwise) {
    return json_numbers<N>(object, name, otherwise);
}

class Reader {
public:
    explicit Reader(Bytes file) : file_(file) {}

    Geometry read() {
        out_.pictures = file_.pictures();
        const cJSON *scene = item("scenes", number(file_.root(), "scene", 0));
        const cJSON *node = nullptr;
        cJSON_ArrayForEach(node, get(scene, "nodes")) {
            read_node(static_cast<std::size_t>(std::max(0.0, cJSON_GetNumberValue(node))), kStill, 0, "/");
        }
        return {std::move(out_), std::move(inside_), std::move(markers_)};
    }

private:
    const cJSON *item(const char *list, std::size_t index) const { return file_.item(list, index); }
    std::vector<double> values(std::size_t index, std::size_t *width) const { return file_.values(index, width); }

    void read_node(std::size_t index, const Matrix &parent, std::size_t depth, const std::string &inside) {
        if (depth > kMostDepth) {
            throw Wrong("nodes inside nodes without end");
        }
        const cJSON *node = item("nodes", index);
        const Matrix place = parent * node_matrix(node);
        const std::string name = cJSON_IsString(get(node, "name")) ? get(node, "name")->valuestring : "room_" + std::to_string(index);
        const std::string here = inside + name + "/";
        if (get(node, "mesh") == nullptr) {
            markers_.push_back({name, to_game(place[12], place[13], place[14], kCentimetres)});
        } else {
            Model model;
            model.name = name;
            const cJSON *primitive = nullptr;
            cJSON_ArrayForEach(primitive, get(item("meshes", number(node, "mesh", 0)), "primitives")) {
                constexpr std::size_t kTriangles = 4;
                if (number(primitive, "mode", kTriangles) == kTriangles) { // (points and lines are nothing here)
                    model.surfaces.push_back(read_surface(primitive, place));
                }
            }
            out_.models.push_back(std::move(model));
            inside_.push_back(here);
        }
        const cJSON *child = nullptr;
        cJSON_ArrayForEach(child, get(node, "children")) {
            read_node(static_cast<std::size_t>(std::max(0.0, cJSON_GetNumberValue(child))), place, depth + 1, here);
        }
    }

    Surface read_surface(const cJSON *primitive, const Matrix &place) {
        Surface surface;
        std::array<double, 4> tint = {1, 1, 1, 1};
        if (get(primitive, "material") != nullptr) {
            const cJSON *material = item("materials", number(primitive, "material", 0));
            const cJSON *shading = get(material, "pbrMetallicRoughness");
            const std::string alpha = cJSON_IsString(get(material, "alphaMode")) ? get(material, "alphaMode")->valuestring : "";
            surface.name = cJSON_IsString(get(material, "name")) ? get(material, "name")->valuestring : "";
            surface.blending = alpha == "BLEND" ? Blending::mixed : Blending::none;
            tint = numbers<4>(shading, "baseColorFactor", tint);
            const cJSON *metal = get(shading, "metallicFactor");
            surface.metal = cJSON_IsNumber(metal) && metal->valuedouble >= 0.5;
            if (const cJSON *texture = get(shading, "baseColorTexture")) {
                surface.picture = static_cast<int>(number(item("textures", number(texture, "index", 0)), "source", 0));
                item("images", static_cast<std::size_t>(surface.picture));
            }
        }
        const cJSON *attributes = get(primitive, "attributes");
        std::size_t width = 0;
        const std::vector<double> positions = attribute(attributes, "POSITION", 3, &width);
        const std::size_t count = positions.size() / 3;
        const auto optional = [&](const char *name, std::size_t least, std::size_t *each) {
            std::vector<double> found = get(attributes, name) != nullptr ? attribute(attributes, name, least, each) : std::vector<double>{};
            if (!found.empty() && found.size() != count * *each) {
                throw Wrong(std::string("a mesh with too few of ") + name);
            }
            return found;
        };
        std::size_t colour_width = 4, uv_width = 2, normal_width = 3;
        const std::vector<double> normals = optional("NORMAL", 3, &normal_width), uvs = optional("TEXCOORD_0", 2, &uv_width),
                                  colours = optional("COLOR_0", 3, &colour_width);
        for (std::size_t i = 0; i < count; i++) {
            Vertex vertex;
            const double x = positions[i * 3], y = positions[i * 3 + 1], z = positions[i * 3 + 2];
            vertex.position = to_game(place[0] * x + place[4] * y + place[8] * z + place[12],
                                      place[1] * x + place[5] * y + place[9] * z + place[13],
                                      place[2] * x + place[6] * y + place[10] * z + place[14], kCentimetres);
            for (const float axis : vertex.position) {
                constexpr float kFarthest = 1e6F; // 10 km: past it whole centimetres are no longer exact
                if (!(std::abs(axis) <= kFarthest)) {
                    throw Wrong("a mesh that reaches farther than 10 km");
                }
            }
            if (!normals.empty()) {
                vertex.normal = turned(place, normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]);
            }
            if (!uvs.empty()) {
                vertex.uv = {static_cast<float>(uvs[i * 2]), static_cast<float>(uvs[i * 2 + 1])};
            }
            for (std::size_t c = 0; c < 4; c++) {
                const double own = c < colour_width && !colours.empty() ? colours[i * colour_width + c] : 1.0;
                vertex.colour[c] = c < 3 ? game_colour(own * tint[c])
                                         : static_cast<std::uint8_t>(std::lround(255 * std::clamp(own * tint[c], 0.0, 1.0)));
            }
            surface.vertices.push_back(vertex);
        }
        read_triangles(primitive, surface, determinant(place) < 0);
        if (normals.empty()) {
            face_outward(surface);
        }
        return surface;
    }

    std::vector<double> attribute(const cJSON *attributes, const char *name, std::size_t least, std::size_t *width) const {
        if (get(attributes, name) == nullptr) {
            throw Wrong(std::string("a mesh without ") + name);
        }
        std::vector<double> out = values(number(attributes, name, 0), width);
        if (*width < least || (*width != least && *width != 4)) {
            throw Wrong(std::string(name) + " of a kind that is not read");
        }
        return out;
    }

    void read_triangles(const cJSON *primitive, Surface &surface, bool mirrored) const {
        if (get(primitive, "indices") != nullptr) {
            std::size_t width = 0;
            for (const double index : values(number(primitive, "indices", 0), &width)) {
                if (index < 0 || index >= static_cast<double>(surface.vertices.size())) {
                    throw Wrong("a triangle with a corner that is not there");
                }
                surface.triangles.push_back(static_cast<std::uint32_t>(index));
            }
        } else {
            for (std::size_t i = 0; i < surface.vertices.size(); i++) {
                surface.triangles.push_back(static_cast<std::uint32_t>(i));
            }
        }
        surface.triangles.resize(surface.triangles.size() / 3 * 3);
        for (std::size_t i = 0; mirrored && i < surface.triangles.size(); i += 3) {
            std::swap(surface.triangles[i + 1], surface.triangles[i + 2]);
        }
    }

    // A normal goes by the matrix's cofactors, so that a squashed node's still stand upright on its faces
    static std::array<float, 3> turned(const Matrix &m, double x, double y, double z) {
        const double side = determinant(m) < 0 ? -1 : 1;
        const std::array<double, 3> n = {
            side * ((m[5] * m[10] - m[6] * m[9]) * x + (m[2] * m[9] - m[1] * m[10]) * y + (m[1] * m[6] - m[2] * m[5]) * z),
            side * ((m[6] * m[8] - m[4] * m[10]) * x + (m[0] * m[10] - m[2] * m[8]) * y + (m[2] * m[4] - m[0] * m[6]) * z),
            side * ((m[4] * m[9] - m[5] * m[8]) * x + (m[1] * m[8] - m[0] * m[9]) * y + (m[0] * m[5] - m[1] * m[4]) * z)};
        const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        return length > 0 ? to_game(n[0] / length, n[1] / length, n[2] / length, 1) : std::array<float, 3>{0, -1, 0};
    }

    // A mesh that came without normals: flat faces
    static void face_outward(Surface &surface) {
        Surface flat = surface;
        flat.vertices.clear();
        for (std::size_t i = 0; i < surface.triangles.size(); i += 3) {
            std::array<Vertex, 3> t = {surface.vertices[surface.triangles[i]], surface.vertices[surface.triangles[i + 1]],
                                       surface.vertices[surface.triangles[i + 2]]};
            std::array<float, 3> u{}, v{};
            for (std::size_t k = 0; k < 3; k++) {
                u[k] = t[1].position[k] - t[0].position[k];
                v[k] = t[2].position[k] - t[0].position[k];
            }
            const std::array<float, 3> n = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
            const float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (std::size_t k = 0; k < 3; k++) {
                if (length > 0) {
                    t[k].normal = {n[0] / length, n[1] / length, n[2] / length};
                }
                flat.triangles[i + k] = static_cast<std::uint32_t>(flat.vertices.size());
                flat.vertices.push_back(t[k]);
            }
        }
        surface = std::move(flat);
    }

    GltfFile file_;
    Models out_;
    std::vector<std::string> inside_;
    std::vector<Marker> markers_;
};

} // namespace

std::optional<Geometry> read_glb(Bytes file, std::string *error) {
    try {
        return Reader(file).read();
    } catch (const Wrong &wrong) {
        if (error != nullptr) {
            *error = wrong.what();
        }
        return std::nullopt;
    }
}

} // namespace port::map
