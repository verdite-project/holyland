// The scenery's solid surfaces first (port/gs/scene/scn_order.h) and where its triangles are
// (port/render/surface_triangles.cpp)
#include "scn_order.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_set>
#include <vector>

#include "render_internal.hpp"
#include "surface_triangles.hpp"

namespace {

int failed = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "failed: %s\n", what);
        failed++;
    }
}

struct Fake {
    scn::SurfaceSort surface;
    char name;
};

// Capitals solid, small letters blended, anything else neither; a letter's triangle is the letter's, so "A" sent after
// "a" is laid exactly over it
std::string ordered(const std::string &in) {
    scn::BlendedTriangles blended;
    std::vector<Fake> draws;
    for (char c : in) {
        const bool solid = c >= 'A' && c <= 'Z', small = c >= 'a' && c <= 'z';
        const uint64_t triangle = uint64_t(solid ? c - 'A' : c - 'a');
        const scn::SurfaceSort sort = solid   ? scn::SurfaceSort::solid
                                      : small ? scn::SurfaceSort::blended
                                              : scn::SurfaceSort::none;
        draws.push_back({blended.sent(sort, {&triangle, 1}), c});
    }
    scn::solid_surfaces_first(std::span<Fake>(draws));
    std::string out;
    for (const Fake &d : draws) {
        out += d.name;
    }
    return out;
}

void orders() {
    const char *cases[][2] = {
        {"", ""},
        {"AaBbCc", "ABCabc"},       // (each ground and what fades over it)
        {"AaBb.CcDd", "ABab.CDcd"}, // (nothing moves across another draw)
        {"aBcAdE", "BacAEd"},       // (A covers a: kept, and nothing moves across it)
        {"aAaAb", "aAaAb"},
        {"aA", "aA"},
        {"a.A", "a.A"},
    };
    for (const auto &c : cases) {
        const std::string out = ordered(c[0]);
        if (out != c[1]) {
            std::fprintf(stderr, "ordered(\"%s\") = \"%s\", not \"%s\"\n", c[0], out.c_str(), c[1]);
            failed++;
        }
    }
}

// A mesh of one batch: these corners, and these triangles of them
RdMeshData mesh_of(uint32_t id, const std::vector<std::array<int32_t, 3>> &corners, std::vector<uint8_t> triangles) {
    RdMeshData mesh{};
    mesh.id = id;
    mesh.format = RD_VF_PACKED16;
    for (const auto &c : corners) {
        mesh.vertices.insert(mesh.vertices.end(), {c[0], c[1], c[2], 1});
        mesh.vertices.resize(mesh.vertices.size() + rd_vertex_words(mesh.format) - 4);
    }
    RdBatch b{};
    b.count = uint32_t(corners.size());
    b.triangles = std::move(triangles);
    RdPart part{};
    part.batch_count = 1;
    part.count = b.count;
    part.triangle_count = uint32_t(b.triangles.size() / 3);
    mesh.batches.push_back(b);
    mesh.parts.push_back(part);
    return mesh;
}

std::vector<uint64_t> numbers(SurfaceTriangles &surfaces, const RdMeshData &mesh, float x, float scale) {
    const float model[4][4] = {{scale, 0, 0, 0}, {0, scale, 0, 0}, {0, 0, scale, 0}, {x, 0, 0, 1}};
    const std::span<const uint64_t> found = surfaces.of(mesh, mesh.parts[0], model);
    return {found.begin(), found.end()};
}

void triangles() {
    SurfaceTriangles surfaces;
    const RdMeshData square = mesh_of(1, {{0, 0, 0}, {100, 0, 0}, {0, 0, 100}, {100, 0, 100}}, {0, 1, 2, 1, 2, 3});
    const std::vector<uint64_t> here = numbers(surfaces, square, 0, 1);
    check(here.size() == 2 && here[0] != here[1], "two triangles, two numbers");
    check(numbers(surfaces, square, 0, 1) == here, "the same again (kept)");
    check(numbers(surfaces, square, 50, 1) != here, "moved: other numbers");
    // the first triangle alone, its corners in another order, made at half the size 25 to the left
    const RdMeshData other = mesh_of(2, {{50, 0, 200}, {250, 0, 0}, {50, 0, 0}}, {0, 1, 2});
    const std::vector<uint64_t> same = numbers(surfaces, other, -25, 0.5f);
    check(same.size() == 1 && same[0] == here[0], "the same place by another mesh and matrix");
    const RdMeshData line = mesh_of(3, {{0, 0, 0}, {0, 0, 0}, {5, 0, 0}}, {0, 1, 2});
    check(numbers(surfaces, line, 0, 1).empty(), "a line is no triangle");
    const float far_away = 1e30f; // (nor anything undefined in its conversion)
    check(numbers(surfaces, square, far_away, 1).size() <= 2, "a place no scenery has");
}

// The set against the standard library's, over many fillings: numbers that share their low bits, past its first size
void sets() {
    scn::TriangleSet set;
    check(set.empty() && !set.contains(0) && !set.contains(7), "nothing in a new one");
    bool as_std = true;
    for (uint64_t filling = 0; filling < 300; filling++) {
        std::unordered_set<uint64_t> want;
        for (uint64_t i = 0; i < 20 + filling * 10; i++) {
            const uint64_t number = (i * i % 97) << 32 | (i * filling) % 211; // (some of them twice; 0 too)
            set.insert(number);
            want.insert(number);
        }
        for (uint64_t high = 0; high < 97; high += 5) {
            for (uint64_t low = 0; low < 211; low++) {
                as_std &= set.contains(high << 32 | low) == want.contains(high << 32 | low);
            }
        }
        set.clear();
        as_std &= set.empty() && std::none_of(want.begin(), want.end(), [&](uint64_t n) { return set.contains(n); });
    }
    check(as_std, "the set holds what was put in since it was emptied");
}

} // namespace

int main() {
    orders();
    sets();
    triangles();
    if (failed == 0) {
        std::puts("scn_order: ok");
    }
    return failed != 0;
}
