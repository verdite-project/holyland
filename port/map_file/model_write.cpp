#include "model_write.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

#include "little_endian.hpp"
#include "strips.hpp"

namespace port::map {
namespace {

using Vec3 = std::array<float, 3>;

Vec3 operator-(const Vec3 &a, const Vec3 &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
float dot(const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

// ---- Cutting triangles up ------------------------------------------------------------------------------------------
constexpr float kMostRepeats = 6.0F;    // of the texture along an edge: a vertex says -8 to 8

using Corner3 = std::array<Vertex, 3>;

Vertex halfway(const Vertex &a, const Vertex &b) {
    Vertex out;
    for (std::size_t i = 0; i < 3; i++) {
        out.position[i] = (a.position[i] + b.position[i]) / 2;
        out.normal[i] = (a.normal[i] + b.normal[i]) / 2;
    }
    for (std::size_t i = 0; i < 2; i++) {
        out.uv[i] = (a.uv[i] + b.uv[i]) / 2;
    }
    for (std::size_t i = 0; i < 4; i++) {
        out.colour[i] = static_cast<std::uint8_t>((a.colour[i] + b.colour[i]) / 2);
    }
    return out;
}

// How much too long an edge is: above 1 it is to be cut. Only its own ends count, so the triangle on its other side
// is cut at the same place and no gap opens.
float excess(const Vertex &a, const Vertex &b, float longest_edge_cm) {
    const Vec3 along = a.position - b.position;
    const float repeats = std::max(std::abs(a.uv[0] - b.uv[0]), std::abs(a.uv[1] - b.uv[1]));
    return std::max(std::sqrt(dot(along, along)) / longest_edge_cm, repeats / kMostRepeats);
}

// false: they are more than kModelTriangles
bool cut_up(const Corner3 &triangle, float longest_edge_cm, std::vector<Corner3> &out) {
    const auto too_long = [longest_edge_cm](const Vertex &a, const Vertex &b) { return excess(a, b, longest_edge_cm); };
    std::vector<Corner3> left = {triangle};
    while (!left.empty()) {
        if (out.size() + left.size() > kModelTriangles) {
            return false;
        }
        const Corner3 t = left.back();
        left.pop_back();
        std::size_t worst = 0;
        for (std::size_t i = 1; i < 3; i++) {
            if (too_long(t[i], t[(i + 1) % 3]) > too_long(t[worst], t[(worst + 1) % 3])) {
                worst = i;
            }
        }
        const Vertex &a = t[worst], &b = t[(worst + 1) % 3], &c = t[(worst + 2) % 3];
        if (too_long(a, b) <= 1.0F) {
            out.push_back(t);
            continue;
        }
        const Vertex middle = halfway(a, b);
        left.push_back({a, middle, c});
        left.push_back({middle, b, c});
    }
    return true;
}

// Texture coordinates moved by whole repeats into what a vertex can say. In steps of 2, so that triangles side by side
// mostly move alike and can share corners.
void settle_repeats(Corner3 &t) {
    constexpr float kStep = 2.0F;
    for (std::size_t axis = 0; axis < 2; axis++) {
        const float middle = (t[0].uv[axis] + t[1].uv[axis] + t[2].uv[axis]) / 3;
        const float move = std::round(middle / kStep) * kStep;
        for (Vertex &vertex : t) {
            vertex.uv[axis] -= move;
        }
    }
}

// ---- A part's blocks of vertices (decomp: ModelPartData; the same 0x90 bytes in every block of the disc's maps) ----
constexpr std::size_t kVertexSize = 0x20, kBlockHead = 0x90, kBlockVertices = 30;
constexpr std::uint32_t kUnpackHead = 0x6C04C0A0, kUnpackTag = 0x6C01C000, kUnpackVertices = 0x6D008001;
constexpr std::uint32_t kStartProgram = 0x14000000, kGoOnProgram = 0x17000000; // after a part's first block, the others
constexpr std::uint16_t kStripStart = 0x8000;

using PackedVertex = std::array<std::uint8_t, kVertexSize>;

std::uint16_t whole(float value) {
    return static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(std::clamp(value, -32768.0F, 32767.0F))));
}

PackedVertex pack(const Vertex &v) {
    constexpr float kOne = 4096.0F, kGsOne = 128.0F / 255.0F;
    PackedVertex out{};
    for (std::size_t i = 0; i < 3; i++) {
        put16(out, i * 2, whole(v.position[i]));
        put16(out, 0x08 + i * 2, whole(v.normal[i] * kOne));
    }
    put16(out, 0x06, 1);
    put16(out, 0x10, whole(v.uv[0] * kOne));
    put16(out, 0x12, whole(v.uv[1] * kOne));
    put16(out, 0x14, 0x1000);
    for (std::size_t i = 0; i < 4; i++) {
        put16(out, 0x18 + i * 2, whole(static_cast<float>(v.colour[i]) * kGsOne));
    }
    return out;
}

std::uint64_t blend_register(Blending blending) {
    constexpr std::uint64_t kMixed = 0x8000000044, kAdded = 0x8000000048; // (colour - screen) * alpha + screen; colour * alpha + screen
    return blending == Blending::added ? kAdded : kMixed;
}

Blob write_block(const ModelSurface &surface, std::span<const PackedVertex> vertices, bool first) {
    constexpr std::uint32_t kPlain = 0x301E4000, kBlended = 0x303E4000; // strips, shaded, textured, with fog
    Blob out(kBlockHead + vertices.size() * kVertexSize + 16);
    const auto count = static_cast<std::uint32_t>(vertices.size());
    put16(out, 0x00, static_cast<std::uint16_t>(out.size() / 16 - 1));
    put32(out, 0x1C, kUnpackHead);
    put64(out, 0x20, 0x1000000000008003);
    put64(out, 0x28, 0xE);
    put64(out, 0x30, 0x60); // TEX1: smooth, near and far
    put64(out, 0x38, 0x14);
    put64(out, 0x40, surface.tex0);
    put64(out, 0x48, 0x06);
    put64(out, 0x50, blend_register(surface.blending));
    put64(out, 0x58, 0x42);
    put32(out, 0x6C, kUnpackTag);
    put32(out, 0x70, 0x8000 | count);
    put32(out, 0x74, surface.blending == Blending::none ? kPlain : kBlended);
    put64(out, 0x78, 0x412);
    put32(out, 0x8C, kUnpackVertices | count * 4 << 16);
    for (std::size_t i = 0; i < vertices.size(); i++) {
        std::copy(vertices[i].begin(), vertices[i].end(),
                  out.begin() + static_cast<std::ptrdiff_t>(kBlockHead + i * kVertexSize));
    }
    put32(out, out.size() - 4, first ? kStartProgram : kGoOnProgram);
    return out;
}

// A surface's triangles as packed vertices, each once, and the triangles' indices of them
struct PackedSurface {
    std::vector<PackedVertex> vertices;
    std::vector<std::uint32_t> triangles;
};

std::optional<PackedSurface> pack_surface(const ModelSurface &surface, float longest_edge_cm) {
    PackedSurface out;
    std::map<PackedVertex, std::uint32_t> numbers;
    std::vector<Corner3> pieces;
    for (std::size_t i = 0; i + 2 < surface.triangles.size(); i += 3) {
        if (!cut_up({surface.vertices[surface.triangles[i]], surface.vertices[surface.triangles[i + 1]],
                     surface.vertices[surface.triangles[i + 2]]}, longest_edge_cm, pieces)) {
            return std::nullopt;
        }
    }
    for (Corner3 &piece : pieces) {
        settle_repeats(piece);
        for (const Vertex &corner : piece) {
            const PackedVertex packed = pack(corner);
            const auto [found, fresh] = numbers.try_emplace(packed, static_cast<std::uint32_t>(out.vertices.size()));
            if (fresh) {
                out.vertices.push_back(packed);
            }
            out.triangles.push_back(found->second);
        }
    }
    return out;
}

// The strips put into blocks, as many as fit in each
std::vector<std::vector<PackedVertex>> fill_blocks(const PackedSurface &surface) {
    std::vector<std::vector<PackedVertex>> blocks;
    for (const Strip &strip : make_strips(surface.triangles, kBlockVertices)) {
        if (blocks.empty() || blocks.back().size() + strip.size() > kBlockVertices) {
            blocks.emplace_back();
        }
        const bool starts_block = blocks.back().empty();
        for (std::size_t i = 0; i < strip.size(); i++) {
            PackedVertex vertex = surface.vertices[strip[i]];
            put16(vertex, 0x0E, i < 2 && !starts_block ? kStripStart : 0);
            blocks.back().push_back(vertex);
        }
    }
    return blocks;
}

// ---- Collision -----------------------------------------------------------------------------------------------------
constexpr std::size_t kMeshHead = 0x50, kStripHead = 0x20, kStripPoint = 0x10, kPoint = 0x10, kListCount = 6;
constexpr std::size_t kStripLongest = 30;
constexpr std::size_t kFewestPoints = 4; // (Collision_TransformMeshPoints never ends with fewer than 3)

// A strip point's three words (decomp: Collision_GetFloorMaterial, Collision_GetSurfaceEffect, Collision_GetBarrierLevel)
std::array<std::uint32_t, 3> material_words(const CollisionTriangle &t) {
    switch (t.list) {
    case CollisionList::wall: return {0xFF, 0, t.kind};
    case CollisionList::floor: return {0, 0xFF, t.kind};
    case CollisionList::second_wall: return {0xFF, t.kind, 0xFF};
    case CollisionList::barrier: return {t.kind, 0, 0xFF};
    case CollisionList::hazard: return {t.kind, 0xFF, 0xFF};
    case CollisionList::water: return {0xFF, 0xFF, 0xFF};
    }
    return {0xFF, 0xFF, 0xFF};
}

class PointList {
public:
    std::uint32_t number(const Vec3 &p) {
        const auto [found, fresh] = numbers_.try_emplace(p, static_cast<std::uint32_t>(points_.size()));
        if (fresh) {
            points_.push_back(p);
        }
        return found->second;
    }
    std::size_t size() const { return points_.size(); }
    const std::vector<Vec3> &points() const { return points_; }

private:
    std::map<Vec3, std::uint32_t> numbers_;
    std::vector<Vec3> points_;
};

Blob write_mesh(std::span<const CollisionTriangle> triangles) {
    PointList points;
    std::map<std::pair<CollisionList, std::uint8_t>, std::vector<std::uint32_t>> groups;
    for (const CollisionTriangle &t : triangles) {
        for (const Vec3 &corner : t.corners) {
            groups[{t.list, t.kind}].push_back(points.number(corner));
        }
    }
    Blob out(kMeshHead);
    std::array<std::uint16_t, kListCount> counts{};
    for (const auto &[key, indices] : groups) {
        const auto list = static_cast<std::size_t>(key.first);
        if (counts[list] == 0) {
            put32(out, 0x18 + list * 4, static_cast<std::uint32_t>(out.size()));
        }
        const std::array<std::uint32_t, 3> words = material_words({{}, key.first, key.second});
        for (const Strip &strip : make_strips(indices, kStripLongest)) {
            std::size_t at = out.size();
            out.resize(at + kStripHead + strip.size() * kStripPoint);
            put16(out, at, static_cast<std::uint16_t>(strip.size()));
            at += kStripHead;
            for (const std::uint32_t point : strip) {
                put32(out, at, point);
                for (std::size_t i = 0; i < words.size(); i++) {
                    put32(out, at + 4 + i * 4, words[i]);
                }
                at += kStripPoint;
            }
            counts[list]++;
        }
    }
    std::uint32_t strips = 0;
    for (std::size_t i = 0; i < kListCount; i++) {
        put16(out, 0x38 + i * 2, counts[i]);
        strips += counts[i];
    }
    float reach = 0;
    const std::size_t points_at = out.size(), point_count = std::max(points.size(), kFewestPoints);
    out.resize(points_at + point_count * kPoint);
    for (std::size_t i = 0; i < point_count; i++) {
        const Vec3 &p = points.points()[std::min(i, points.size() - 1)];
        for (std::size_t axis = 0; axis < 3; axis++) {
            put_float(out, points_at + i * kPoint + axis * 4, p[axis]);
        }
        put_float(out, points_at + i * kPoint + 12, 1.0F);
        reach = std::max(reach, std::sqrt(dot(p, p)));
    }
    put32(out, 0x00, strips);
    put32(out, 0x04, kMeshHead);
    put32(out, 0x08, static_cast<std::uint32_t>(points_at));
    put32(out, 0x0C, static_cast<std::uint32_t>(point_count));
    put_float(out, 0x10, reach);
    put32(out, 0x14, static_cast<std::uint32_t>(out.size()));
    return out;
}

std::size_t point_count(std::span<const CollisionTriangle> triangles) {
    PointList points;
    for (const CollisionTriangle &t : triangles) {
        for (const Vec3 &corner : t.corners) {
            points.number(corner);
        }
    }
    return points.size();
}

float middle_of(const CollisionTriangle &t, std::size_t axis) {
    return t.corners[0][axis] + t.corners[1][axis] + t.corners[2][axis];
}

// Halved along the longer side of the floor plan until each half is small enough
void write_meshes(std::span<CollisionTriangle> triangles, std::vector<Blob> &out) {
    if (triangles.empty()) {
        return;
    }
    if (point_count(triangles) <= kCollisionPoints) {
        out.push_back(write_mesh(triangles));
        return;
    }
    std::array<float, 3> width{};
    for (const std::size_t axis : {std::size_t{0}, std::size_t{2}}) {
        const auto [low, high] = std::minmax_element(triangles.begin(), triangles.end(), [axis](const auto &a, const auto &b) {
            return middle_of(a, axis) < middle_of(b, axis);
        });
        width[axis] = middle_of(*high, axis) - middle_of(*low, axis);
    }
    const std::size_t axis = width[0] > width[2] ? 0 : 2, half = triangles.size() / 2;
    std::nth_element(triangles.begin(), triangles.begin() + static_cast<std::ptrdiff_t>(half), triangles.end(),
                     [axis](const auto &a, const auto &b) { return middle_of(a, axis) < middle_of(b, axis); });
    write_meshes(triangles.first(half), out);
    write_meshes(triangles.subspan(half), out);
}

// ---- Sorting a room's triangles into lists ---------------------------------------------------------------------------
constexpr float kStepHeight = 75.0F;  // what the player walks up (Player_CollideWithMap)
constexpr float kFloorSlope = 0.6F;   // the normal's part upward: about 53 degrees
constexpr float kCeilingSlope = 0.5F; // downward
constexpr float kSmooth = 0.85F;      // two triangles at an edge are one surface: about 30 degrees

using WholePoint = std::array<std::int32_t, 3>;

WholePoint whole_point(const Vec3 &p) {
    return {static_cast<std::int32_t>(std::lround(p[0])), static_cast<std::int32_t>(std::lround(p[1])),
            static_cast<std::int32_t>(std::lround(p[2]))};
}

Vec3 normal_of(const CollisionTriangle &t) {
    const Vec3 n = cross(t.corners[1] - t.corners[0], t.corners[2] - t.corners[0]);
    const float length = std::sqrt(dot(n, n));
    return length > 0 ? Vec3{n[0] / length, n[1] / length, n[2] / length} : Vec3{};
}

// The walls joined into surfaces, each with its highest and lowest y (y down: high is the smaller)
class WallSurfaces {
public:
    explicit WallSurfaces(std::span<const CollisionTriangle> triangles) : parent_(triangles.size()) {
        std::map<std::pair<WholePoint, WholePoint>, std::vector<std::size_t>> edges;
        for (std::size_t i = 0; i < triangles.size(); i++) {
            parent_[i] = i;
            top_.push_back(triangles[i].corners[0][1]);
            bottom_.push_back(top_.back());
            for (const Vec3 &corner : triangles[i].corners) {
                top_[i] = std::min(top_[i], corner[1]);
                bottom_[i] = std::max(bottom_[i], corner[1]);
            }
            if (triangles[i].list != CollisionList::wall) {
                continue;
            }
            for (std::size_t k = 0; k < 3; k++) {
                WholePoint a = whole_point(triangles[i].corners[k]), b = whole_point(triangles[i].corners[(k + 1) % 3]);
                edges[std::minmax(a, b)].push_back(i);
            }
        }
        for (const auto &[edge, sides] : edges) {
            for (std::size_t i = 1; i < sides.size(); i++) {
                if (std::abs(dot(normal_of(triangles[sides[0]]), normal_of(triangles[sides[i]]))) > kSmooth) {
                    join(sides[0], sides[i]);
                }
            }
        }
    }

    float top(std::size_t triangle) { return top_[root(triangle)]; }
    float height(std::size_t triangle) { return bottom_[root(triangle)] - top_[root(triangle)]; }

private:
    std::size_t root(std::size_t i) {
        while (parent_[i] != i) {
            i = parent_[i] = parent_[parent_[i]];
        }
        return i;
    }
    void join(std::size_t a, std::size_t b) {
        a = root(a);
        b = root(b);
        parent_[b] = a;
        top_[a] = std::min(top_[a], top_[b]);
        bottom_[a] = std::max(bottom_[a], bottom_[b]);
    }

    std::vector<std::size_t> parent_;
    std::vector<float> top_, bottom_;
};

} // namespace

std::optional<Blob> write_model(std::span<const ModelSurface> surfaces, float longest_edge_cm) {
    constexpr std::size_t kHead = 0x40, kTail = 0x10; // the file's head with its one part; the disc's end with 16 zeros
    Blob out(kHead);
    std::uint16_t blocks = 0;
    for (const ModelSurface &surface : surfaces) {
        const auto packed = pack_surface(surface, longest_edge_cm);
        if (!packed) {
            return std::nullopt;
        }
        for (const std::vector<PackedVertex> &vertices : fill_blocks(*packed)) {
            const Blob block = write_block(surface, vertices, blocks == 0);
            out.insert(out.end(), block.begin(), block.end());
            blocks++;
        }
    }
    out.resize(out.size() + kTail);
    put32(out, 0x00, static_cast<std::uint32_t>(out.size()));
    put16(out, 0x04, 1); // parts
    for (std::size_t axis = 0; axis < 3; axis++) {
        put_float(out, 0x10 + 0x18 + axis * 4, 1.0F); // its scale
    }
    put32(out, 0x10 + 0x24, kHead);
    put16(out, 0x10 + 0x28, blocks);
    return out;
}

std::vector<Blob> write_collision(std::span<const CollisionTriangle> triangles) {
    std::vector<CollisionTriangle> kept;
    std::copy_if(triangles.begin(), triangles.end(), std::back_inserter(kept),
                 [](const CollisionTriangle &t) { return normal_of(t) != Vec3{}; });
    std::vector<Blob> out;
    write_meshes(kept, out);
    return out;
}

void sort_collision(std::span<CollisionTriangle> triangles) {
    std::vector<WholePoint> floor_points;
    for (CollisionTriangle &t : triangles) {
        const float up = -normal_of(t)[1];
        t.list = up > kFloorSlope ? CollisionList::floor : up < -kCeilingSlope ? CollisionList::second_wall : CollisionList::wall;
        if (t.list == CollisionList::floor) {
            for (const Vec3 &corner : t.corners) {
                floor_points.push_back(whole_point(corner));
            }
        }
    }
    std::sort(floor_points.begin(), floor_points.end());
    WallSurfaces walls(triangles);
    for (std::size_t i = 0; i < triangles.size(); i++) {
        if (triangles[i].list != CollisionList::wall || walls.height(i) > kStepHeight) {
            continue;
        }
        const bool leads_up = std::any_of(triangles[i].corners.begin(), triangles[i].corners.end(), [&](const Vec3 &corner) {
            return std::abs(corner[1] - walls.top(i)) < 1.0F &&
                   std::binary_search(floor_points.begin(), floor_points.end(), whole_point(corner));
        });
        if (leads_up) {
            triangles[i].list = CollisionList::floor;
        }
    }
}

} // namespace port::map
