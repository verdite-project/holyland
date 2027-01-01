// port/ui/pointer_marks.cpp: the pointer's reticle and arrow cover what they should, at any window's size
#include "pointer_marks.hpp"

#include <cmath>
#include <cstdio>

namespace {

int failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

// The red and alpha at a point, the triangles blended in their order
struct Seen {
    float red = 0, alpha = 0;
};
Seen seen_at(const ui::MarkShape &shape, float x, float y) {
    Seen seen;
    for (size_t i = 0; i + 2 < shape.indices.size(); i += 3) {
        const ui::Vertex &a = shape.vertices[shape.indices[i]], &b = shape.vertices[shape.indices[i + 1]],
                         &c = shape.vertices[shape.indices[i + 2]];
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::fabs(area) < 1e-6f) {
            continue;
        }
        const float v = ((x - a.x) * (c.y - a.y) - (y - a.y) * (c.x - a.x)) / area;
        const float w = ((b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x)) / area;
        const float u = 1 - v - w;
        if (u < 0 || v < 0 || w < 0) {
            continue;
        }
        const float alpha = (u * a.a + v * b.a + w * c.a) / 255, red = (u * a.r + v * b.r + w * c.r) / 255;
        seen = {red + seen.red * (1 - alpha), alpha + seen.alpha * (1 - alpha)};
    }
    return seen;
}

void sound(const ui::MarkShape &shape) {
    CHECK(!shape.vertices.empty() && shape.indices.size() % 3 == 0);
    for (uint32_t index : shape.indices) {
        CHECK(index < shape.vertices.size());
    }
    for (const ui::Vertex &v : shape.vertices) {
        CHECK(std::isfinite(v.x) && std::isfinite(v.y));
        CHECK(v.r <= v.a && v.g <= v.a && v.b <= v.a); // (premultiplied)
    }
}

} // namespace

int main() {
    for (uint32_t height : {240u, 1080u, 4320u}) {
        const float s = float(height) / 1080;
        const ui::MarkShape reticle = ui::reticle_shape(height), arrow = ui::arrow_shape(height);
        sound(reticle);
        sound(arrow);
        CHECK(seen_at(reticle, 0.1f * s, 0.1f * s).red > 0.5f);
        CHECK(seen_at(reticle, 30 * s, 0.1f).alpha == 0.0f);
        CHECK(seen_at(arrow, 12 * s, 12 * s).red > 0.5f);
        CHECK(seen_at(arrow, 30 * s, 32 * s).alpha == 0.0f); // (the notch)
        CHECK(seen_at(arrow, -6 * s - 2, -6 * s - 2).alpha == 0.0f);
    }
    const ui::MarkShape reticle = ui::reticle_shape(1080), arrow = ui::arrow_shape(1080);
    CHECK(seen_at(reticle, 14, 0.1f).red > 0.5f && seen_at(reticle, 0.1f, -14).red > 0.5f); // (the ring)
    CHECK(seen_at(reticle, 8, 0.1f).alpha == 0.0f);                                          // (the gap)
    CHECK(seen_at(reticle, 16.2f, 0.1f).red < 0.1f && seen_at(reticle, 16.2f, 0.1f).alpha > 0.4f); // (the dark edge)
    CHECK(seen_at(arrow, 17, 20).red < 0.5f && seen_at(arrow, 17, 20).alpha > 0.4f);
    std::printf(failures != 0 ? "%d failed\n" : "pointer_marks: all passed\n", failures);
    return failures != 0;
}
