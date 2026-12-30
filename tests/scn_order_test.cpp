// The scenery's solid surfaces first (port/gs/scene/scn_order.h) and where the blended ones hide them
// (port/render/blended_cover.cpp)
#include "scn_order.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "render_internal.hpp"

namespace {

using scn::SurfaceSort;

int failed = 0;

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "failed: %s\n", what);
        failed++;
    }
}

// Places as the screen's pixels, the GS's Z and w
constexpr std::array<float, 16> TO_SCREEN = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1728, 1824, 0, 1};

SurfaceShape shape_of(std::vector<std::array<float, 3>> corners, std::vector<uint32_t> triangles) {
    SurfaceShape s;
    s.low = s.high = corners[0];
    for (const auto &c : corners) {
        for (size_t a = 0; a < 3; a++) {
            s.low[a] = std::min(s.low[a], c[a]);
            s.high[a] = std::max(s.high[a], c[a]);
        }
    }
    s.corners = std::move(corners);
    s.triangles = std::move(triangles);
    return s;
}

SurfaceShape square(float x, float y, float size, float z) {
    return shape_of({{x, y, z}, {x + size, y, z}, {x, y + size, z}, {x + size, y + size, z}}, {0, 1, 2, 1, 2, 3});
}

// (a surface of its own, as the shapes kept are)
PlacedSurface at_place(const SurfaceShape &shape, const std::array<float, 16> &to_screen = TO_SCREEN) {
    return {std::make_shared<const SurfaceShape>(shape), to_screen};
}

struct Fake {
    SurfaceSort surface;
    char name;
};

// Capitals solid, small letters blended, anything else neither. Each letter a square of its own, but "A" lies behind
// "a", "B" behind "b" ...
std::string ordered(const std::string &in) {
    scn::BlendedSurfaces blended;
    std::vector<Fake> draws;
    for (char c : in) {
        const bool solid = c >= 'A' && c <= 'Z', small = c >= 'a' && c <= 'z';
        const SurfaceShape at = square(float(solid ? c - 'A' : small ? c - 'a' : 0) * 24.0f, 40, 20, solid ? 100 : 200);
        const SurfaceSort sort = solid ? SurfaceSort::solid : small ? SurfaceSort::blended : SurfaceSort::none;
        draws.push_back({blended.sent(sort, at_place(at)), c});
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
        {"aBcAdE", "BacAEd"},       // (A is behind a: kept, and nothing moves across it)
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

bool hidden(const SurfaceShape &blended, const SurfaceShape &solid, const std::array<float, 16> &to_screen = TO_SCREEN) {
    BlendedCover cover;
    cover.add(at_place(blended, to_screen));
    return cover.hides(at_place(solid, to_screen));
}

void covers() {
    const SurfaceShape veil = square(100, 100, 100, 500);
    check(hidden(veil, square(120, 120, 20, 400)), "behind it");
    check(!hidden(veil, square(120, 120, 20, 600)), "before it");
    check(hidden(veil, square(120, 120, 20, 500)), "at its Z");
    check(hidden(veil, square(120, 120, 20, 500.6f)), "nearer by less than a step of the GS's Z");
    check(!hidden(veil, square(120, 120, 20, 501)), "nearer by a step");
    check(!hidden(veil, square(200, 100, 100, 400)), "beside it, an edge shared");
    check(!hidden(veil, square(300, 300, 50, 400)), "elsewhere");
    check(hidden(square(-60, 100, 50, 500), square(-60, 100, 50, 400)), "a little outside the screen");
    check(hidden(square(-9000, -9000, 20000, 500), square(120, 120, 20, 400)), "larger than the screen");
    check(!hidden(square(1e30f, 0, 1e30f, 500), square(120, 120, 20, 400)), "a place no scenery has");
    // (a solid whose box is behind it and beside it, but which itself is only beside it)
    check(!hidden(square(100, 100, 40, 500), shape_of({{100, 300, 400}, {300, 100, 400}, {300, 300, 400}}, {0, 1, 2})),
          "its box, not itself");

    BlendedCover cover;
    const SurfaceShape behind = square(120, 120, 20, 400);
    check(cover.empty() && !cover.hides(at_place(behind)) && !cover.hides({}), "nothing added hides nothing");
    cover.add({});
    check(cover.hides(at_place(behind)), "one of no known place is everywhere");
    cover.clear();
    check(cover.empty() && !cover.hides(at_place(behind)), "cleared");
    cover.add(at_place(veil));
    check(cover.hides({}), "nor is a solid of no known place moved");
    // one behind the second alone of two, asked after one that is behind neither
    cover.clear();
    const SurfaceShape further = square(300, 100, 100, 500);
    cover.add(at_place(veil));
    cover.add(at_place(further));
    check(!cover.hides(at_place(square(120, 120, 20, 600))), "before both");
    check(cover.hides(at_place(square(320, 120, 20, 400))), "behind the second");
    check(cover.hides(at_place(square(120, 120, 20, 400))), "then behind the first");
    check(!cover.hides(at_place(square(210, 120, 80, 400))), "between them");
}

// Seen in perspective: x, y by w, w the depth, Z nearer larger
void eyes() {
    const std::array<float, 16> eye = {300, 0, 0, 0, 0, 300, 0, 0, 2048, 2048, 0, 1, 0, 0, 100000, 0};
    const auto wall = [](float depth, float half) {
        return shape_of({{-half, -half, depth}, {half, -half, depth}, {-half, half, depth}, {half, half, depth}},
                        {0, 1, 2, 1, 2, 3});
    };
    check(hidden(wall(100, 50), wall(200, 50), eye), "farther from the eye");
    check(!hidden(wall(200, 50), wall(100, 50), eye), "nearer to it");
    // a floor from behind the eye to far off, over a floor below it
    const auto floor = [](float y) {
        return shape_of({{-500, y, -300}, {500, y, -300}, {-500, y, 900}, {500, y, 900}}, {0, 1, 2, 1, 2, 3});
    };
    check(hidden(floor(50), floor(80), eye), "a floor that goes past the eye, one below it");
    check(!hidden(floor(80), floor(50), eye), "... and one above it");
    check(!hidden(wall(-100, 50), wall(-200, 50), eye), "behind the eye");
    // surfaces past one side of the screen and its border (64 pixels) or part way over it: at depth 100 a pixel is 1/3
    const auto beside = [](float x, float y, float depth) {
        return shape_of({{x, y, depth}, {x + 40, y, depth}, {x, y + 40, depth}, {x + 40, y + 40, depth}}, {0, 1, 2, 1, 2, 3});
    };
    const SurfaceShape far_wall = wall(200, 2000);
    const struct {
        float x, y;
        bool seen;
    } places[] = {{-166, 0, true}, {-170, 0, false}, {126, 0, true}, {130, 0, false},
                  {0, -134, true}, {0, -138, false}, {0, 94, true},  {0, 98, false}};
    for (const auto &at : places) {
        check(hidden(beside(at.x, at.y, 100), far_wall, eye) == at.seen, "a surface over a side of the screen, or past it");
        check(hidden(wall(50, 2000), beside(at.x, at.y, 100), eye) == at.seen, "... and one behind a surface everywhere");
    }
    // from behind the eye, beside it, to far off before it
    const SurfaceShape slope = shape_of({{-900, 50, -300}, {-800, 50, -300}, {0, 50, 900}, {100, 50, 900}}, {0, 1, 2, 1, 2, 3});
    check(hidden(wall(2000, 9000), slope, eye) == false && hidden(slope, wall(2000, 9000), eye), "one that starts behind the eye");
}

// Random surfaces drawn as sent and as ordered, at each of the cover's samples: the same picture
void pictures() {
    std::mt19937 random(4);
    const auto upto = [&](int n) { return int(random() % unsigned(n)); };
    size_t moved = 0;
    for (int scene = 0; scene < 400; scene++) {
        struct Sent {
            SurfaceSort surface;
            bool blended;
            int number;
            SurfaceShape shape;
        };
        std::vector<Sent> draws;
        scn::BlendedSurfaces blended;
        for (int i = 0; i < 24; i++) {
            std::vector<std::array<float, 3>> corners;
            const float x = float(upto(560)), y = float(upto(380)), z = float(upto(6) * 50 + 10);
            for (int c = 0; c < 3; c++) {
                corners.push_back({x + float(upto(160)), y + float(upto(160)), z + float(upto(3) * 20)});
            }
            Sent s{SurfaceSort::none, upto(2) == 0, i, shape_of(std::move(corners), {0, 1, 2})};
            s.surface = blended.sent(s.blended ? SurfaceSort::blended : SurfaceSort::solid, at_place(s.shape));
            draws.push_back(std::move(s));
        }
        const auto picture = [&] {
            std::vector<uint32_t> out;
            for (float y = 2; y < 448; y += 4) {
                for (float x = 2; x < 640; x += 4) {
                    uint32_t colour = 1;
                    double z = 0;
                    for (const Sent &s : draws) {
                        const auto &a = s.shape.corners[0], &b = s.shape.corners[1], &c = s.shape.corners[2];
                        const double area = double(b[0] - a[0]) * (c[1] - a[1]) - double(c[0] - a[0]) * (b[1] - a[1]);
                        const double u = (double(x - a[0]) * (c[1] - a[1]) - double(c[0] - a[0]) * (y - a[1])) / area;
                        const double v = (double(b[0] - a[0]) * (y - a[1]) - double(x - a[0]) * (b[1] - a[1])) / area;
                        const double edge = 1e-4; // (on an edge either may be right)
                        if (area == 0 || !(u > edge && v > edge && u + v < 1 - edge)) {
                            continue;
                        }
                        const double at = std::floor(a[2] + u * (b[2] - a[2]) + v * (c[2] - a[2]) + 1e-3);
                        if (at >= z) {
                            z = at;
                            // (what a blended one shows depends on all it was drawn over, in order)
                            colour = (s.blended ? colour * 31u : 0u) + uint32_t(s.number) + 2u;
                        }
                    }
                    out.push_back(colour);
                }
            }
            return out;
        };
        const std::vector<uint32_t> as_sent = picture();
        scn::solid_surfaces_first(std::span<Sent>(draws));
        for (size_t i = 0; i < draws.size(); i++) {
            moved += draws[i].number != int(i);
        }
        if (picture() != as_sent) {
            std::fprintf(stderr, "scene %d is another picture ordered\n", scene);
            failed++;
        }
    }
    check(moved > 1000, "some were moved");
}

void shapes() {
    RdMeshData mesh{};
    mesh.id = 7;
    mesh.format = RD_VF_PACKED16;
    const size_t words = rd_vertex_words(mesh.format);
    mesh.vertices.resize(5 * words);
    for (size_t v = 0; v < 5; v++) {
        mesh.vertices[v * words] = int32_t(v) * 10;
        mesh.vertices[v * words + 2] = -int32_t(v);
    }
    RdBatch first{}, second{};
    first.count = 2;
    second.first = 2;
    second.count = 3;
    second.triangles = {0, 1, 2};
    mesh.batches = {first, second};
    RdPart part{};
    part.batch_count = 2;
    SurfaceShapes kept;
    const std::shared_ptr<const SurfaceShape> s = kept.of(mesh, part);
    check(s != nullptr && s->corners.size() == 5 && s->triangles == std::vector<uint32_t>{2, 3, 4}, "the part's triangles");
    check(s != nullptr && s->low == std::array<float, 3>{0, 0, -4} && s->high == std::array<float, 3>{40, 0, 0}, "its box");
    check(kept.of(mesh, part) == s, "the same again (kept)");
    mesh.format = RD_VF_FLOAT_SKIN;
    check(kept.of(mesh, part) == nullptr, "not a format it reads");
}

} // namespace

int main() {
    orders();
    covers();
    eyes();
    pictures();
    shapes();
    if (failed == 0) {
        std::puts("scn_order: ok");
    }
    return failed != 0;
}
