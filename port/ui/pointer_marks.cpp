// What is drawn for a Wii Remote's pointer (port/ui/pointer_marks.hpp)
//
// Painting works in the HUD's pixels (448 to the picture's height) round a sprite's middle, each of the window's pixels
// the mean of a few places in it. Edges are distances, negative inside.
#include "pointer_marks.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace ui {
namespace {

constexpr float hud_lines = 448.0f;
constexpr float pi = std::numbers::pi_v<float>;
constexpr int samples = 3; // across and down a pixel
constexpr int halo_texels = 64; // (a halo is soft: it needs no more at any window's size)
constexpr int gap_texels = 1;

struct Point {
    float x, y;
};
struct Rgb {
    float r, g, b;
};
constexpr Rgb black = {0, 0, 0}, white = {1, 1, 1};

Rgb operator*(Rgb c, float by) {
    return {c.r * by, c.g * by, c.b * by};
}

// Premultiplied; light added has no alpha
struct Paint {
    float r = 0, g = 0, b = 0, a = 0;

    void over(Rgb c, float alpha) {
        r = std::min(c.r, 1.0f) * alpha + r * (1 - alpha);
        g = std::min(c.g, 1.0f) * alpha + g * (1 - alpha);
        b = std::min(c.b, 1.0f) * alpha + b * (1 - alpha);
        a = alpha + a * (1 - alpha);
    }
};
Paint light(float by) {
    return {by, by, by, 0};
}

struct Brush {
    const HudPicture &frame; // the HUD's
    float soft; // how wide an edge is: one of the window's pixels

    float inside(float distance) const { return std::clamp(0.5f - distance / soft, 0.0f, 1.0f); }
};

Rgb rgb(const std::array<float, 4> &c) {
    return {c[0], c[1], c[2]};
}

float mix(float from, float to, float part) {
    return from + (to - from) * part;
}

// ---- Metal and stone ------------------------------------------------------------------------------------------------
constexpr float metal_light = 1.5f; // (at the HUD's own brightness a mark this small is lost)

// The stone of the bars' edge
Rgb stone(const Brush &brush, Point p) {
    return rgb(brush.frame.at(150.0f + p.x * 3.0f, 22.5f + p.y * 0.3f)) * metal_light;
}
constexpr Rgb gold = {0.80f, 0.68f, 0.42f};

// ---- Shapes --------------------------------------------------------------------------------------------------------
float to_segment(Point p, Point a, Point b) {
    const Point along = {b.x - a.x, b.y - a.y}, from = {p.x - a.x, p.y - a.y};
    const float part = std::clamp((from.x * along.x + from.y * along.y) / (along.x * along.x + along.y * along.y), 0.0f, 1.0f);
    return std::hypot(from.x - along.x * part, from.y - along.y * part);
}

// How far p is outside a polygon
float to_polygon(Point p, std::span<const Point> corners) {
    float distance = 1e9f;
    bool inside = false;
    for (size_t i = 0; i < corners.size(); i++) {
        const Point a = corners[i], b = corners[(i + 1) % corners.size()];
        distance = std::min(distance, to_segment(p, a, b));
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
            inside = !inside;
        }
    }
    return inside ? -distance : distance;
}

constexpr float outline = 0.8f, outline_alpha = 0.75f; // the dark edge that shows a mark on a bright wall

// ---- The stud ------------------------------------------------------------------------------------------------------
// A lozenge of gold round stone, open in the middle but for a glass bead that takes the magic's colour
constexpr float stud_reach = 5.4f, stud_rim = 0.8f, stud_stone = 0.7f, stud_bead = 0.85f;
constexpr float stud_kick = 0.45f;                // how much larger an attack makes it
constexpr float way_from = 8.2f, way_goes = 2.5f; // the way's point from the middle: a slow turn, and as much more a fast one

// How far p is outside the lozenge
float to_stud(Point p) {
    return (std::fabs(p.x) + std::fabs(p.y) - stud_reach) * std::numbers::sqrt2_v<float> / 2;
}
Paint stud_body(const Brush &brush, Point p) {
    const float d = to_stud(p), band = stud_rim + stud_stone;
    const float sun = 1.0f - 0.10f * (p.x + 1.6f * p.y); // (lit from above, as the HUD's metal)
    Paint out;
    out.over(black, brush.inside(d - outline) * brush.inside(-d - band - outline * 0.6f) * outline_alpha);
    out.over(stone(brush, p) * sun, brush.inside(d) * brush.inside(-d - band));
    out.over(gold * (1.15f * sun), brush.inside(d) * brush.inside(-d - stud_rim));
    const float bead = std::hypot(p.x, p.y) - stud_bead;
    out.over(black, brush.inside(bead - outline * 0.6f) * outline_alpha);
    out.over(Rgb{0.89f, 0.80f, 0.58f} * (1.05f - 0.25f * (p.x + p.y)), brush.inside(bead));
    return out;
}
Paint stud_bead_light(const Brush &brush, Point p) {
    Paint out;
    out.over(white, brush.inside(std::hypot(p.x, p.y) - stud_bead));
    return out;
}
Paint stud_halo(const Brush &, Point p) {
    const float off = std::max(to_stud(p), 0.0f) / 3.0f;
    return light(std::exp(-off * off) * 0.8f);
}
// The point that shows the way, to the right
constexpr std::array<Point, 3> way_point = {{{1.5f, 0}, {-1.2f, 2.0f}, {-1.2f, -2.0f}}};
Paint stud_way(const Brush &brush, Point p) {
    const float d = to_polygon(p, way_point);
    Paint out;
    out.over(black, brush.inside(d - outline * 0.8f) * outline_alpha);
    out.over(gold * (p.y < 0 ? 1.2f : 0.85f), brush.inside(d));
    return out;
}

// ---- Its sprites ----------------------------------------------------------------------------------------------------
using Painter = Paint (*)(const Brush &, Point);

struct Layer {
    MarkSprite PaintedMark::*sprite;
    Painter paint;
    float half; // the sprite's
};
constexpr std::array<Layer, 4> layers = {{{&PaintedMark::body, stud_body, 7},
                                          {&PaintedMark::bead, stud_bead_light, 2},
                                          {&PaintedMark::halo, stud_halo, 14},
                                          {&PaintedMark::way, stud_way, 3}}};

// ---- Painting ------------------------------------------------------------------------------------------------------
uint8_t to_byte(float value) {
    return uint8_t(std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
}

void paint_sprite(PaintedMark &mark, const MarkSprite &sprite, Painter paint, const HudPicture &frame) {
    const float texel = 2 * sprite.half / float(sprite.side);
    const Brush brush = {frame, texel};
    for (int y = 0; y < sprite.side; y++) {
        for (int x = 0; x < sprite.side; x++) {
            Paint sum;
            for (int i = 0; i < samples * samples; i++) {
                const Point at = {(float(x) + (float(i % samples) + 0.5f) / samples) * texel - sprite.half,
                                  (float(y) + (float(i / samples) + 0.5f) / samples) * texel - sprite.half};
                const Paint p = paint(brush, at);
                sum = {sum.r + p.r, sum.g + p.g, sum.b + p.b, sum.a + p.a};
            }
            uint8_t *out = &mark.rgba[(size_t(sprite.y + y) * size_t(mark.width) + size_t(sprite.x + x)) * 4];
            constexpr float all = samples * samples;
            out[0] = to_byte(sum.r / all);
            out[1] = to_byte(sum.g / all);
            out[2] = to_byte(sum.b / all);
            out[3] = to_byte(sum.a / all);
        }
    }
}

// ---- Laying out ----------------------------------------------------------------------------------------------------
struct Colour {
    uint8_t r, g, b, a;
};
constexpr float ghost_strength = 0.6f, ghost_smallest = 0.5f;

Colour colour_of(const std::array<float, 3> &tint, float strength) {
    return {to_byte(tint[0] * strength), to_byte(tint[1] * strength), to_byte(tint[2] * strength), 255};
}

// The sprite as it is, this much of it
Colour even(float strength) {
    const uint8_t all = to_byte(strength);
    return {all, all, all, all};
}

// How a sprite is put down: turned clockwise, then moved, in HUD pixels
struct Placing {
    Point middle = {0, 0};
    float angle = 0;
    float scale = 1;
};

Point turned(Point p, float angle) {
    const float sine = std::sin(angle), cosine = std::cos(angle);
    return {p.x * cosine - p.y * sine, p.x * sine + p.y * cosine};
}

class Layout {
public:
    // All of it `shown`, 0 to 1
    Layout(const PaintedMark &mark, float shown) : mark_(mark), shown_(shown) {}

    void add(const MarkSprite &sprite, Colour colour, const Placing &placing = {}) {
        const uint32_t first = uint32_t(shape_.vertices.size());
        const float left = float(sprite.x) / float(mark_.width), right = float(sprite.x + sprite.side) / float(mark_.width);
        const float top = float(sprite.y) / float(mark_.height), bottom = float(sprite.y + sprite.side) / float(mark_.height);
        const float h = sprite.half * placing.scale;
        add_corner({-h, -h}, left, top, colour, placing);
        add_corner({h, -h}, right, top, colour, placing);
        add_corner({h, h}, right, bottom, colour, placing);
        add_corner({-h, h}, left, bottom, colour, placing);
        shape_.indices.insert(shape_.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    }

    MarkShape take() { return std::move(shape_); }

private:
    void add_corner(Point corner, float u, float v, Colour colour, const Placing &placing) {
        const Point at = turned(corner, placing.angle);
        shape_.vertices.push_back({(at.x + placing.middle.x) * mark_.pixels, (at.y + placing.middle.y) * mark_.pixels,
                                   faded(colour.r), faded(colour.g), faded(colour.b), faded(colour.a), u, v});
    }
    uint8_t faded(uint8_t channel) const { return uint8_t(std::lround(float(channel) * shown_)); }

    const PaintedMark &mark_;
    float shown_;
    MarkShape shape_;
};

// The stud as it was there, smaller and fainter the longer ago. Mostly light, so that the dark edges do not smear
void lay_out_ghost(Layout &layout, const PaintedMark &mark, const Ghost &ghost) {
    const uint8_t seen = to_byte(ghost_strength * ghost.strength * ghost.strength);
    layout.add(mark.body, {seen, seen, seen, uint8_t(seen / 4)},
               {{ghost.x, ghost.y}, 0, mix(ghost_smallest, 1, ghost.strength)});
}

// An attack turns it a quarter, after which it is as it was, and lights it
void lay_out_stud(Layout &layout, const PaintedMark &mark, const ReticleLook &look) {
    const Placing struck = {{0, 0}, look.strike * pi / 2, 1 + stud_kick * look.strike};
    const uint8_t worn = to_byte(mix(0.6f, 1, look.power)); // (duller while the power gauge is down)
    layout.add(mark.body, {worn, worn, worn, 255}, struck);
    layout.add(mark.bead, {to_byte(look.tint[0] * look.fill), to_byte(look.tint[1] * look.fill),
                           to_byte(look.tint[2] * look.fill), to_byte(look.fill)}, struck);
    layout.add(mark.halo, colour_of({gold.r, gold.g, gold.b}, look.strike * 0.8f), struck);
}

void lay_out_way(Layout &layout, const PaintedMark &mark, Way turn) {
    const float speed = std::min(std::hypot(turn.x, turn.y), 1.0f);
    if (speed > 0.01f) {
        const float angle = std::atan2(turn.y, turn.x);
        layout.add(mark.way, even(std::min(speed * 4, 1.0f)), {turned({way_from + way_goes * speed, 0}, angle), angle});
    }
}

// The magic's light, which spreads as it goes (additive: no alpha in the sprite)
void lay_out_flash(Layout &layout, const PaintedMark &mark, const ReticleLook &look) {
    if (look.flash > 0.004f) {
        const float spread = (1 - look.flash) * std::min(look.flash * 4, 1.0f);
        layout.add(mark.halo, colour_of(look.tint, look.flash), {.scale = 1 + 0.25f * spread});
    }
}

} // namespace

PaintedMark paint_mark(const HudPicture &frame, uint32_t window_height) {
    PaintedMark mark;
    mark.pixels = float(std::max(window_height, 1u)) / hud_lines;
    for (const Layer &layer : layers) {
        const int exact = std::max(int(std::ceil(2 * layer.half * mark.pixels)), 1);
        MarkSprite &sprite = mark.*layer.sprite;
        sprite = {layer.half, mark.width, 0, layer.sprite == &PaintedMark::halo ? halo_texels : exact};
        mark.width += sprite.side + gap_texels;
        mark.height = std::max(mark.height, sprite.side);
    }
    mark.rgba.assign(size_t(mark.width) * size_t(mark.height) * 4, 0);
    for (const Layer &layer : layers) {
        paint_sprite(mark, mark.*layer.sprite, layer.paint, frame);
    }
    return mark;
}

MarkShape lay_out_mark(const PaintedMark &mark, const ReticleLook &look, const std::vector<Ghost> &ghosts) {
    Layout layout(mark, look.shown);
    for (const Ghost &ghost : ghosts) {
        lay_out_ghost(layout, mark, ghost);
    }
    lay_out_stud(layout, mark, look);
    lay_out_way(layout, mark, look.turn);
    lay_out_flash(layout, mark, look);
    return layout.take();
}

} // namespace ui
