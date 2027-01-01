// What is drawn for a Wii Remote's pointer (port/ui/pointer_marks.hpp)
//
// Painting works in the HUD's pixels (448 to the picture's height) round a sprite's middle, each of the window's pixels
// the mean of a few places in it. All of it but the shade is light, added to the picture.
#include "pointer_marks.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ui {
namespace {

constexpr float hud_lines = 448.0f;
constexpr int samples = 3; // across and down a pixel
constexpr int gap_texels = 1;

struct Point {
    float x, y;
};
// Premultiplied; light added has no alpha
struct Paint {
    float r = 0, g = 0, b = 0, a = 0;
};
Paint light(float by) {
    return {by, by, by, 0};
}

float mix(float from, float to, float part) {
    return from + (to - from) * part;
}

// ---- The ember -----------------------------------------------------------------------------------------------------
// A soft fall from 1 at the middle to nothing at `reach`
float soft(float distance, float reach) {
    const float part = std::clamp(1 - distance / reach, 0.0f, 1.0f);
    return part * part * (3 - 2 * part);
}
// How far p is from the middle of a flame: drawn out upward, drawn in below
float to_flame(Point p) {
    const float up = soft(p.y + 2.5f, 5); // (1 above it, 0 below, with no seam between)
    return std::hypot(p.x * mix(1.0f, 1.25f, up), p.y * mix(1.1f, 0.72f, up));
}

constexpr float shade_half = 7, glow_half = 9, core_half = 3, tongue_half = 8;

// A dimness round it, which shows it on a bright wall
Paint ember_shade(Point p) {
    return {0, 0, 0, 0.6f * soft(std::hypot(p.x, p.y), shade_half)};
}
Paint ember_glow(Point p) {
    const float near = soft(to_flame(p), 3.6f), far = soft(to_flame(p), 6.4f);
    return light(0.6f * near + 0.35f * far);
}
Paint ember_core(Point p) {
    return light(std::min(1.5f * soft(to_flame(p), 2.1f), 1.0f));
}
// A tongue of it to the right, thinner the further
Paint ember_tongue(Point p) {
    if (p.x <= 0) {
        return light(0);
    }
    const float along = p.x / tongue_half;
    return light(soft(std::fabs(p.y), mix(1.9f, 0.3f, along)) * (1 - along) * std::min(p.x, 1.0f));
}

// ---- Its sprites ----------------------------------------------------------------------------------------------------
struct Layer {
    MarkSprite PaintedMark::*sprite;
    Paint (*paint)(Point);
    float half; // the sprite's
};
constexpr std::array<Layer, 4> layers = {{{&PaintedMark::shade, ember_shade, shade_half},
                                          {&PaintedMark::glow, ember_glow, glow_half},
                                          {&PaintedMark::core, ember_core, core_half},
                                          {&PaintedMark::tongue, ember_tongue, tongue_half}}};

// ---- Painting ------------------------------------------------------------------------------------------------------
uint8_t to_byte(float value) {
    return uint8_t(std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
}

void paint_sprite(PaintedMark &mark, const MarkSprite &sprite, Paint (*paint)(Point)) {
    const float texel = 2 * sprite.half / float(sprite.side);
    for (int y = 0; y < sprite.side; y++) {
        for (int x = 0; x < sprite.side; x++) {
            Paint sum;
            for (int i = 0; i < samples * samples; i++) {
                const Point at = {(float(x) + (float(i % samples) + 0.5f) / samples) * texel - sprite.half,
                                  (float(y) + (float(i / samples) + 0.5f) / samples) * texel - sprite.half};
                const Paint p = paint(at);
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
using Tint = std::array<float, 3>;
constexpr Tint ember_core_colour = {1.0f, 0.90f, 0.70f}, ember_colour = {0.85f, 0.42f, 0.13f};
constexpr float dull = 0.5f;          // while the power gauge is empty
constexpr float struck_larger = 0.7f; // how much an attack makes the glow
constexpr float cast_larger = 0.9f;   // and a cast

Colour colour_of(const Tint &tint, float strength) {
    return {to_byte(tint[0] * strength), to_byte(tint[1] * strength), to_byte(tint[2] * strength), 255};
}

// An ember's own colour, turned to the magic's as far as the gauge is full
Tint glow_colour(const ReticleLook &look) {
    Tint out;
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = mix(ember_colour[i] * 0.6f, look.tint[i], std::clamp(look.fill, 0.0f, 1.0f));
    }
    return out;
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

// A spark left there, smaller and fainter the longer ago
void lay_out_ghost(Layout &layout, const PaintedMark &mark, const Ghost &ghost, const Tint &colour) {
    layout.add(mark.core, colour_of(colour, 0.5f * ghost.strength), {{ghost.x, ghost.y}, 0, mix(0.3f, 0.75f, ghost.strength)});
}

void lay_out_ember(Layout &layout, const PaintedMark &mark, const ReticleLook &look, const Tint &colour) {
    const float alight = mix(dull, 1, look.power) * look.waver;
    layout.add(mark.shade, {255, 255, 255, 255});
    layout.add(mark.glow, colour_of(colour, alight), {.scale = look.waver});
    layout.add(mark.glow, colour_of(ember_core_colour, look.strike), {.scale = 1 + struck_larger * look.strike});
    layout.add(mark.glow, colour_of(look.tint, look.flash), {.scale = 1 + cast_larger * look.flash});
    layout.add(mark.core, colour_of(ember_core_colour, alight), {.scale = 1 + 0.3f * look.strike});
}

// It leans the way the view turns, further the faster
void lay_out_lean(Layout &layout, const PaintedMark &mark, Way turn, const Tint &colour) {
    const float speed = std::min(std::hypot(turn.x, turn.y), 1.0f);
    if (speed > 0.01f) {
        const Placing lean = {{0, 0}, std::atan2(turn.y, turn.x), mix(0.65f, 1.1f, speed)};
        layout.add(mark.tongue, colour_of(colour, std::min(speed * 4, 1.0f)), lean);
        layout.add(mark.tongue, colour_of(ember_core_colour, 0.5f * std::min(speed * 4, 1.0f)), lean);
    }
}

} // namespace

PaintedMark paint_mark(uint32_t window_height) {
    PaintedMark mark;
    mark.pixels = float(std::max(window_height, 1u)) / hud_lines;
    for (const Layer &layer : layers) {
        const int exact = std::max(int(std::ceil(2 * layer.half * mark.pixels)), 1);
        MarkSprite &sprite = mark.*layer.sprite;
        sprite = {layer.half, mark.width, 0, exact};
        mark.width += sprite.side + gap_texels;
        mark.height = std::max(mark.height, sprite.side);
    }
    mark.rgba.assign(size_t(mark.width) * size_t(mark.height) * 4, 0);
    for (const Layer &layer : layers) {
        paint_sprite(mark, mark.*layer.sprite, layer.paint);
    }
    return mark;
}

MarkShape lay_out_mark(const PaintedMark &mark, const ReticleLook &look, const std::vector<Ghost> &ghosts) {
    Layout layout(mark, look.shown);
    const Tint colour = glow_colour(look);
    for (const Ghost &ghost : ghosts) {
        lay_out_ghost(layout, mark, ghost, colour);
    }
    lay_out_ember(layout, mark, look, colour);
    lay_out_lean(layout, mark, look.turn, colour);
    return layout.take();
}

} // namespace ui
