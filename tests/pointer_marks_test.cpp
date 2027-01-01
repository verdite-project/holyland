// port/ui/pointer_marks.cpp: the reticle covers what it should, at any window's size, and shows the
// play; its ghosts fade
#include "pointer_marks.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

extern "C" {
// (hud_art.cpp's; the disc is not read here)
int port_disc_find_member(const char *, uint32_t *, uint32_t *) {
    return 0;
}
int port_disc_read(uint32_t, uint32_t, void *) {
    return 0;
}
}

namespace {
int failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: %s\\n", __FILE__, __LINE__, #cond);                                                \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

// What is seen at a place in HUD pixels from the one pointed at, over black, the triangles blended in their order
struct Seen {
    float red = 0, blue = 0, alpha = 0;
};
Seen seen_at(const ui::PaintedMark &mark, const ui::MarkShape &shape, float hud_x, float hud_y) {
    const float x = hud_x * mark.pixels, y = hud_y * mark.pixels;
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
        const int tx = int((u * a.u + v * b.u + w * c.u) * float(mark.width)), ty = int((u * a.v + v * b.v + w * c.v) * float(mark.height));
        CHECK(tx >= 0 && ty >= 0 && tx <= mark.width && ty <= mark.height);
        const uint8_t *texel = &mark.rgba[(size_t(std::min(ty, mark.height - 1)) * size_t(mark.width) + size_t(std::min(tx, mark.width - 1))) * 4];
        const float alpha = float(texel[3]) * float(a.a) / 65025;
        seen = {float(texel[0]) * float(a.r) / 65025 + seen.red * (1 - alpha),
                float(texel[2]) * float(a.b) / 65025 + seen.blue * (1 - alpha), alpha + seen.alpha * (1 - alpha)};
    }
    return seen;
}

void sound(const ui::PaintedMark &mark, const ui::MarkShape &shape) {
    CHECK(mark.rgba.size() == size_t(mark.width) * size_t(mark.height) * 4);
    CHECK(!shape.vertices.empty() && !shape.indices.empty() && shape.indices.size() % 3 == 0);
    for (uint32_t index : shape.indices) {
        CHECK(index < shape.vertices.size());
    }
    for (const ui::Vertex &v : shape.vertices) {
        CHECK(std::isfinite(v.x) && std::isfinite(v.y));
        CHECK(v.u >= -1e-4f && v.u <= 1.0001f && v.v >= -1e-4f && v.v <= 1.0001f);
    }
}

ui::ReticleLook magic(float fill, float flash) {
    ui::ReticleLook look;
    look.fill = fill;
    look.flash = flash;
    look.tint = {0, 0, 1};
    return look;
}

void stud(const ui::PaintedMark &mark) {
    const ui::MarkShape rest = ui::lay_out_mark(mark, {}, {});
    ui::ReticleLook turning;
    turning.turn = {0, 0.8f};
    const ui::MarkShape down = ui::lay_out_mark(mark, turning, {});
    CHECK(seen_at(mark, rest, 0.1f, -4.9f).red > 0.5f);                                       // (the gold)
    CHECK(seen_at(mark, rest, 1.95f, 0.1f).alpha < 0.3f && seen_at(mark, rest, 0.1f, 10.2f).alpha == 0); // (what is aimed at shows)
    CHECK(seen_at(mark, down, 0.1f, 10.2f).alpha > 0.5f && seen_at(mark, down, 0.1f, -10.2f).alpha == 0);
}

void struck(const ui::PaintedMark &mark) {
    ui::ReticleLook look;
    look.strike = 1;
    const ui::MarkShape rest = ui::lay_out_mark(mark, {}, {}), struck = ui::lay_out_mark(mark, look, {});
    CHECK(seen_at(mark, struck, 0.1f, -7).red > 0.5f && seen_at(mark, rest, 0.1f, -7).red < 0.1f); // (larger, and lit)
    look.strike = 0;
    look.power = 0;
    CHECK(seen_at(mark, ui::lay_out_mark(mark, look, {}), 0.1f, -4.9f).red < seen_at(mark, rest, 0.1f, -4.9f).red * 0.8f);
}

void magic_shows(const ui::PaintedMark &mark) {
    const ui::MarkShape empty = ui::lay_out_mark(mark, magic(0, 0), {}), full = ui::lay_out_mark(mark, magic(1, 0), {});
    const ui::MarkShape cast = ui::lay_out_mark(mark, magic(0, 1), {});
    CHECK(seen_at(mark, full, 0.1f, 0.1f).blue > 0.8f && seen_at(mark, full, 0.1f, 0.1f).red < 0.2f); // (the bead)
    CHECK(seen_at(mark, empty, 0.1f, 0.1f).red > 0.5f);
    CHECK(seen_at(mark, cast, 7, 0.1f).blue > seen_at(mark, empty, 7, 0.1f).blue + 0.3f); // (a cast's light reaches past it)
}

void ghosts(const ui::PaintedMark &mark) {
    const ui::ReticleLook look;
    const ui::MarkShape trail = ui::lay_out_mark(mark, look, {{-90, 0, 0.2f}, {-60, 0, 0.9f}});
    float near = 0, far = 0;
    for (float y = -12; y <= 12; y += 0.97f) {
        for (float x = -12; x <= 12; x += 0.97f) {
            near += seen_at(mark, trail, -60 + x, y).red;
            far += seen_at(mark, trail, -90 + x, y).red;
        }
    }
    CHECK(near > 2 * far && far > 0);
}

void gone(const ui::PaintedMark &mark) {
    ui::ReticleLook look;
    look.shown = 0;
    for (const ui::Vertex &v : ui::lay_out_mark(mark, look, {{5, 5, 1}}).vertices) {
        CHECK(v.r == 0 && v.g == 0 && v.b == 0 && v.a == 0);
    }
}
} // namespace

int main() {
    const ui::HudPicture plain;
    for (uint32_t height : {1u, 240u, 1080u, 4320u}) {
        const ui::PaintedMark mark = ui::paint_mark(plain, height);
        for (float part : {0.0f, 0.001f, 0.5f, 1.0f}) {
            const ui::MarkShape shape = ui::lay_out_mark(mark, magic(part, part), {});
            sound(mark, shape);
            CHECK(seen_at(mark, shape, 30, 0.1f).alpha == 0);
        }
    }
    for (uint32_t height : {720u, 2160u}) {
        const ui::PaintedMark mark = ui::paint_mark(plain, height);
        stud(mark);
        struck(mark);
        magic_shows(mark);
        ghosts(mark);
        gone(mark);
    }
    std::printf(failures != 0 ? "%d failed\n" : "pointer_marks: all passed\n", failures);
    return failures != 0;
}
