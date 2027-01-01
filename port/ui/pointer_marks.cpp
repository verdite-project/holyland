// What is drawn for a Wii Remote's pointer (port/ui/pointer_marks.hpp)
#include "pointer_marks.hpp"

#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace ui {
namespace {

struct Point {
    float x, y;
};
struct Colour {
    uint8_t r, g, b, a; // premultiplied
};
constexpr Colour gold = {226, 208, 160, 240}, dark = {0, 0, 0, 170}, clear = {0, 0, 0, 0};
constexpr float window_lines = 1080.0f; // the sizes below are for a window this high
constexpr float smoothed = 1.0f;        // pixels from a side's colour to clear
constexpr int ring_sides = 48;

uint32_t add(MarkShape &shape, Point at, Colour c) {
    shape.vertices.push_back({at.x, at.y, c.r, c.g, c.b, c.a, 0.0f, 0.0f});
    return uint32_t(shape.vertices.size() - 1);
}

void add_quad(MarkShape &shape, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    shape.indices.insert(shape.indices.end(), {a, b, c, a, c, d});
}

// A band between two rings of points round the middle, from one colour to the other
void add_band(MarkShape &shape, float inner, Colour inner_colour, float outer, Colour outer_colour) {
    const uint32_t first = uint32_t(shape.vertices.size());
    for (int i = 0; i <= ring_sides; i++) {
        const float angle = 2.0f * std::numbers::pi_v<float> * float(i) / ring_sides;
        const Point way = {std::cos(angle), std::sin(angle)};
        add(shape, {way.x * inner, way.y * inner}, inner_colour);
        add(shape, {way.x * outer, way.y * outer}, outer_colour);
    }
    for (uint32_t i = 0; i < ring_sides; i++) {
        const uint32_t at = first + i * 2;
        add_quad(shape, at, at + 1, at + 3, at + 2);
    }
}

// A ring `inner` to `outer` from the middle; inner 0: a dot
void add_ring(MarkShape &shape, float inner, float outer, Colour colour) {
    if (inner > smoothed) {
        add_band(shape, inner - smoothed / 2, clear, inner + smoothed / 2, colour);
        inner += smoothed / 2;
    }
    add_band(shape, inner, colour, outer - smoothed / 2, colour);
    add_band(shape, outer - smoothed / 2, colour, outer + smoothed / 2, clear);
}

// The point moved out by `by` from the sides before and after it (the points go round clockwise, y down)
Point moved_out(Point before, Point at, Point after, float by) {
    auto outward = [](Point from, Point to) {
        const float length = std::hypot(to.x - from.x, to.y - from.y);
        return Point{(to.y - from.y) / length, -(to.x - from.x) / length};
    };
    const Point a = outward(before, at), b = outward(at, after);
    const float scale = by / std::fmax(1.0f + a.x * b.x + a.y * b.y, 0.25f); // (a sharp corner's is held back)
    return {at.x + (a.x + b.x) * scale, at.y + (a.y + b.y) * scale};
}

// A shape all of which is seen from its first point, `grown` pixels larger all round
void add_shape(MarkShape &shape, std::span<const Point> points, float grown, Colour colour) {
    const uint32_t first = uint32_t(shape.vertices.size()), count = uint32_t(points.size());
    for (uint32_t i = 0; i < count; i++) {
        const Point before = points[(i + count - 1) % count], after = points[(i + 1) % count];
        add(shape, moved_out(before, points[i], after, grown - smoothed / 2), colour);
        add(shape, moved_out(before, points[i], after, grown + smoothed / 2), clear);
    }
    for (uint32_t i = 1; i + 1 < count; i++) {
        shape.indices.insert(shape.indices.end(), {first, first + i * 2, first + i * 2 + 2});
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t at = first + i * 2, next = first + (i + 1) % count * 2;
        add_quad(shape, at, at + 1, next + 1, next);
    }
}

} // namespace

MarkShape reticle_shape(uint32_t window_height) {
    const float size = float(window_height) / window_lines;
    MarkShape shape;
    add_ring(shape, 11.0f * size, 17.0f * size, dark);
    add_ring(shape, 0.0f, 4.5f * size, dark);
    add_ring(shape, 12.5f * size, 15.5f * size, gold);
    add_ring(shape, 0.0f, 3.0f * size, gold);
    return shape;
}

MarkShape arrow_shape(uint32_t window_height) {
    const float size = float(window_height) / window_lines;
    const std::array<Point, 4> points = {
        {{0.0f, 0.0f}, {34.0f * size, 14.0f * size}, {17.0f * size, 19.0f * size}, {11.0f * size, 36.0f * size}}};
    MarkShape shape;
    add_shape(shape, points, 2.0f * size, dark);
    add_shape(shape, points, 0.0f, gold);
    return shape;
}

} // namespace ui
