// The keys and the mouse's buttons as pictures (key_pictures.h): each a shape standing on the board (a height above it
// at each point, a light legend on it), lit as black plastic from one light, its shadow under it.
#include "key_pictures.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <utility>

#include "key_letters.h"

namespace pcr {

// The things a key or a mouse is drawn as: a shape on the board, in texels from its picture's corner
class KeyDrawing::Shape {
public:
    virtual ~Shape() = default;
    // How far outside its outline a point is (negative: inside)
    virtual float outside(float x, float y) const = 0;
    // How high it stands at a point inside it, texels above the board
    virtual float height(float x, float y) const = 0;
    // How much of the light legend colour a point inside it has, 0 (the plastic) to 1
    virtual float legend(float x, float y) const = 0;
    // How high it stands at most
    virtual float tallest() const = 0;
    // How much light its plastic and its legend give back, red, green and blue (linear)
    virtual std::array<double, 3> plastic() const;
    virtual std::array<double, 3> legend_colour() const;
};

namespace {

using Shape = KeyDrawing::Shape;

constexpr uint32_t draw_samples = 4; // (across a finer texel, each way)

uint32_t byte(double v) {
    return uint32_t(std::clamp(std::lround(v), 0l, 255l));
}

struct RoundedBox {
    float x0, y0, x1, y1, radius;

    // How far outside its edge a point is (negative: inside)
    float distance(float x, float y) const {
        float dx = x - std::clamp(x, x0 + radius, x1 - radius), dy = y - std::clamp(y, y0 + radius, y1 - radius);
        return std::sqrt(dx * dx + dy * dy) - radius;
    }
};

// A key one U wide (a letter key's) is a U square with a gap round it; each U more adds a U, as the keys of a real
// keyboard are spaced
constexpr float key_gap = 3.0f; // (between two keys side by side)
constexpr float key_height = key_unit - key_gap;
// How much of its sides shows (left and right, back, front: seen a little from the front) and how tall it stands
constexpr float key_side = 1.9f, key_back = 0.8f, key_front = 3.6f, key_tall = 2.6f;
constexpr float key_corner = 1.7f, key_top_corner = 1.5f;
constexpr float key_dish = 0.22f; // (how deep its top is scooped, side to side)
constexpr float shadow_dy = 0.7f, shadow_soft = 1.4f, shadow_alpha = 0.6f;
constexpr float key_label_margin = 1.6f, key_label_height = 7.0f; // (the most the label is)

// The plastic and the light, in linear light. Seen from the front and a little above; lit from above, behind and to
// the left, as a room light is.
struct Material {
    double plastic, legend;  // (how much light each gives back, of what falls on it)
    double ambient;          // (light from everywhere, against the light's 1)
    double gloss, sheen;     // (a sharp highlight's and a broad one's strength)
    uint32_t gloss_power, sheen_power;
};
constexpr Material material = {0.012, 0.62, 0.45, 0.22, 0.012, 70, 6};
constexpr std::array<double, 3> light_from = {-0.38, -0.62, 0.69}; // (x right, y down the picture, z toward the eye)
constexpr std::array<double, 3> eye_at = {0.0, 0.42, 0.91};
constexpr std::array<double, 3> tint = {1.0, 1.0, 1.04}; // (the plastic's: a little cool)

} // namespace

std::array<double, 3> KeyDrawing::Shape::plastic() const {
    return {material.plastic, material.plastic, material.plastic};
}
std::array<double, 3> KeyDrawing::Shape::legend_colour() const {
    return {material.legend, material.legend, material.legend};
}

namespace {

std::array<double, 3> normalised(std::array<double, 3> v) {
    double length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    return {v[0] / length, v[1] / length, v[2] / length};
}

double dot(const std::array<double, 3> &a, const std::array<double, 3> &b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

uint32_t srgb_byte(double linear) {
    linear = std::clamp(linear, 0.0, 1.0);
    double v = linear <= 0.0031308 ? 12.92 * linear : 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
    return byte(255 * v);
}

// The light's directions, the same at every point
struct Lighting {
    std::array<double, 3> light, half; // (toward the light; halfway between it and the eye)
};

Lighting lighting() {
    const std::array<double, 3> light = normalised(light_from), eye = normalised(eye_at);
    return {light, normalised({light[0] + eye[0], light[1] + eye[1], light[2] + eye[2]})};
}

double to_power(double v, uint32_t power) {
    double out = 1;
    for (; power != 0; power >>= 1, v *= v) {
        out = power & 1 ? out * v : out;
    }
    return out;
}

// A shape's colour at a point inside it, linear
std::array<double, 3> lit(const Shape &shape, const Lighting &from, float x, float y) {
    constexpr float e = 0.12f;
    const std::array<double, 3> normal = normalised({-(shape.height(x + e, y) - shape.height(x - e, y)) / (2 * e),
                                                     -(shape.height(x, y + e) - shape.height(x, y - e)) / (2 * e), 1.0});
    const double ink = shape.legend(x, y);
    const std::array<double, 3> plastic = shape.plastic(), legend = shape.legend_colour();
    const double facing = std::max(dot(normal, from.light), 0.0), towards_half = std::max(dot(normal, from.half), 0.0);
    // (darker where it meets the board: the light it lets past)
    const double occlusion = 0.45 + 0.55 * std::clamp(double(shape.height(x, y)) / (0.6 * shape.tallest()), 0.0, 1.0);
    const double falling = (material.ambient * (0.6 + 0.4 * normal[2]) + facing) * occlusion;
    const double shine = (material.gloss * (1 - ink * 0.7) * to_power(towards_half, material.gloss_power) +
                          material.sheen * to_power(towards_half, material.sheen_power)) *
                         occlusion;
    std::array<double, 3> out;
    for (size_t i = 0; i < out.size(); i++) {
        out[i] = (plastic[i] + (legend[i] - plastic[i]) * ink) * falling * tint[i] + shine;
    }
    return out;
}

// A key: its body (where it meets the board), its top face and its label
class Key final : public Shape {
public:
    Key(std::string_view text, float width_u)
        : body_{key_gap / 2, key_gap / 2, key_gap / 2 + key_unit * width_u - key_gap, key_gap / 2 + key_height,
                key_corner},
          top_{body_.x0 + key_side, body_.y0 + key_back, body_.x1 - key_side, body_.y1 - key_front, key_top_corner},
          label_(fitted_label(text, top_)) {}

    float outside(float x, float y) const override {
        return body_.distance(x, y);
    }
    float height(float x, float y) const override {
        float outside_top = top_.distance(x, y);
        if (outside_top <= 0) {
            float across = (2 * x - top_.x0 - top_.x1) / (top_.x1 - top_.x0);
            return key_tall - key_dish * (1 - across * across);
        }
        float inside_body = std::max(-body_.distance(x, y), 0.0f);
        float s = inside_body / (inside_body + outside_top); // (0 at the board, 1 at the top face's edge)
        // (steep near the board, rounding over into the top)
        return key_tall * float(1 - std::pow(1 - s, 2.4));
    }
    float legend(float x, float y) const override {
        return top_.distance(x, y) <= 0 ? label_.ink(x, y) : 0.0f;
    }
    float tallest() const override {
        return key_tall;
    }

private:
    static LetterText fitted_label(std::string_view text, const RoundedBox &top) {
        float height = key_label_height, room = top.x1 - top.x0 - 2 * key_label_margin;
        if (float unit_width = LetterText::width_for(key_font(), text, 1); unit_width > 0) {
            height = std::min(height, room / unit_width);
        }
        return LetterText(key_font(), text, (top.x0 + top.x1) / 2, (top.y0 + top.y1) / 2, height);
    }

    RoundedBox body_, top_;
    LetterText label_;
};

// A mouse seen from above, its front up, a U square: its two buttons split by a groove, the wheel between them and
// two buttons on its left side; the button bound lit in the legend's colour, the wheel turned with an arrow behind it
enum class MouseButton { none, left, middle, right, back, forward, wheel_up, wheel_down };

constexpr float mouse_x = key_unit / 2, mouse_y = key_unit / 2 - 0.3f; // (its middle)
constexpr float mouse_half_width = 5.9f, mouse_half_length = 9.4f;
constexpr float mouse_tall = 2.8f;
constexpr float mouse_squareness = 2.7f; // (its outline's power: 2 an ellipse, higher squarer)
constexpr float mouse_split = mouse_y - 0.2f * mouse_half_length; // (where the buttons end, down it)
constexpr float groove_width = 0.35f, groove_depth = 0.45f;

class Mouse final : public Shape {
public:
    explicit Mouse(MouseButton lit) : lit_(lit) {}

    float outside(float x, float y) const override {
        return (reach(x, y) - 1.0f) * mouse_half_width;
    }
    float height(float x, float y) const override {
        float r = std::min(reach(x, y), 1.0f);
        // (a low dome, rounding steeply down at its edge; highest behind its middle, where the palm lies)
        float back = 0.85f + 0.15f * std::clamp((y - mouse_y) / mouse_half_length + 0.3f, 0.0f, 1.0f);
        float h = mouse_tall * back * std::pow(1.0f - std::pow(r, 4.0f), 0.45f);
        // (the grooves round the buttons: down the middle in front, across where they end)
        if (y < mouse_split) {
            h -= groove(x - mouse_x);
        }
        h -= groove(y - mouse_split) * (std::abs(x - mouse_x) < mouse_half_width ? 1.0f : 0.0f);
        if (on_wheel(x, y)) {
            h += 0.25f;
        }
        return std::max(h, 0.0f);
    }
    float legend(float x, float y) const override {
        const float side = mouse_half_width * width_at(y) * 0.74f;
        switch (lit_) {
        case MouseButton::left: return y < mouse_split - groove_width && x < mouse_x - groove_width && !on_wheel(x, y);
        case MouseButton::right: return y < mouse_split - groove_width && x > mouse_x + groove_width && !on_wheel(x, y);
        case MouseButton::middle: return on_wheel(x, y);
        case MouseButton::back: return x < mouse_x - side && y > mouse_y + 0.4f && y < mouse_y + 3.4f;
        case MouseButton::forward: return x < mouse_x - side && y > mouse_y - 3.0f && y < mouse_y - 0.2f;
        case MouseButton::wheel_up: return on_wheel(x, y) || on_arrow(x, arrow_middle - y);
        case MouseButton::wheel_down: return on_wheel(x, y) || on_arrow(x, y - arrow_middle);
        case MouseButton::none: return 0.0f;
        }
        return 0.0f;
    }
    float tallest() const override {
        return mouse_tall;
    }

private:
    // (a little narrower at its front than its back)
    static float width_at(float y) {
        return 1.0f + 0.1f * std::clamp((y - mouse_y) / mouse_half_length, -1.0f, 1.0f);
    }
    // How far out a point is, its outline 1
    static float reach(float x, float y) {
        float dx = std::abs(x - mouse_x) / (mouse_half_width * width_at(y)), dy = std::abs(y - mouse_y) / mouse_half_length;
        return std::pow(std::pow(dx, mouse_squareness) + std::pow(dy, mouse_squareness), 1.0f / mouse_squareness);
    }
    static float groove(float d) {
        return groove_depth * std::exp(-(d * d) / (groove_width * groove_width));
    }
    static bool on_wheel(float x, float y) {
        return std::abs(x - mouse_x) < 1.0f && y > mouse_y - 0.66f * mouse_half_length && y < mouse_y - 0.3f * mouse_half_length;
    }
    // The arrow of a wheel turned, where the palm lies: a triangle, `ahead` how far a point is towards its tip
    static constexpr float arrow_middle = mouse_y + 3.0f, arrow_half_length = 2.2f, arrow_half_width = 3.0f;
    static bool on_arrow(float x, float ahead) {
        return std::abs(ahead) < arrow_half_length &&
               std::abs(x - mouse_x) < arrow_half_width * (arrow_half_length - ahead) / (2 * arrow_half_length);
    }

    MouseButton lit_;
};

// The mouse button a binding's name is, if it is one
bool mouse_button_of(std::string_view key_name, MouseButton &out) {
    static constexpr std::array<std::pair<std::string_view, MouseButton>, 8> named = {{
        {"Mouse", MouseButton::none},        {"Mouse left", MouseButton::left},   {"Mouse middle", MouseButton::middle}, {"Mouse right", MouseButton::right},
        {"Mouse 4", MouseButton::back},      {"Mouse 5", MouseButton::forward},
        {"Mouse wheel up", MouseButton::wheel_up}, {"Mouse wheel down", MouseButton::wheel_down},
    }};
    for (const auto &[name, button] : named) {
        if (name == key_name) {
            out = button;
            return true;
        }
    }
    return false;
}

// A GameCube controller's or a Wii Remote's button, seen from above in a U square
enum class Outline { round, bean, bar, shoulder };

struct ControllerButton {
    std::string_view name; // (as the bindings' pictures ask for it: "GameCube A")
    std::string_view letters;
    Outline outline;
    float size;                    // (round: its radius; bean: half its thickness; the others: half its height)
    float away_x, away_y;          // (bean: which way from A it lies, a unit vector: it curves round A)
    float letter_height;           // (a capital's, texels)
    std::array<double, 3> plastic; // (linear)
    double legend;
};

constexpr std::array<double, 3> gamecube_green = {0.0, 0.36, 0.25}, gamecube_red = {0.52, 0.02, 0.03},
                                gamecube_grey = {0.42, 0.42, 0.45}, gamecube_purple = {0.13, 0.09, 0.42},
                                wii_white = {0.72, 0.74, 0.76};
constexpr std::array<ControllerButton, 14> controller_buttons = {{
    {"GameCube A", "A", Outline::round, 10.0f, 0, 0, 11.0f, gamecube_green, 0.8},
    {"GameCube B", "B", Outline::round, 7.6f, 0, 0, 8.5f, gamecube_red, 0.8},
    {"GameCube X", "X", Outline::bean, 4.9f, 0.966f, -0.259f, 7.0f, gamecube_grey, 0.01},
    {"GameCube Y", "Y", Outline::bean, 4.9f, -0.259f, -0.966f, 7.0f, gamecube_grey, 0.01},
    {"GameCube Z", "Z", Outline::bar, 5.0f, 0, 0, 7.0f, gamecube_purple, 0.8},
    {"GameCube ZL", "ZL", Outline::bar, 5.0f, 0, 0, 7.0f, gamecube_purple, 0.8},
    {"GameCube L", "L", Outline::shoulder, 8.0f, 0, 0, 9.5f, gamecube_grey, 0.01},
    {"GameCube R", "R", Outline::shoulder, 8.0f, 0, 0, 9.5f, gamecube_grey, 0.01},
    {"Wii A", "A", Outline::round, 9.6f, 0, 0, 11.0f, wii_white, 0.03}, // (B is the trigger beneath, Z the Nunchuk's)
    {"Wii B", "B", Outline::shoulder, 8.6f, 0, 0, 9.5f, wii_white, 0.03},
    {"Wii 1", "1", Outline::round, 7.6f, 0, 0, 8.5f, wii_white, 0.03},
    {"Wii 2", "2", Outline::round, 7.6f, 0, 0, 8.5f, wii_white, 0.03},
    {"Wii C", "C", Outline::round, 7.6f, 0, 0, 8.5f, wii_white, 0.03},
    {"Wii Z", "Z", Outline::bar, 7.4f, 0, 0, 9.0f, wii_white, 0.03},
}};

constexpr float pad_middle = key_unit / 2, pad_tall = 2.4f, pad_edge = 3.0f; // (its rounded edge is this wide)
constexpr float bean_arc = 11.0f;                         // (how far a bean's middle line is from the point it curves round)
constexpr float bean_end_cos = 0.891f, bean_end_sin = 0.454f; // (its ends, 27 degrees either way)
constexpr float bean_outward = 0.6f;                      // (so its bent ends and its middle fill the square evenly)
constexpr float bar_half_width = 9.6f, shoulder_half_width = 9.0f;

class PadFace final : public Shape {
public:
    explicit PadFace(const ControllerButton &button)
        : button_(button), letters_(key_font(), button.letters, letters_x(button), letters_y(button), button.letter_height) {}

    float outside(float x, float y) const override {
        const float dx = x - pad_middle, dy = y - pad_middle, size = button_.size;
        switch (button_.outline) {
        case Outline::round: return std::sqrt(dx * dx + dy * dy) - size;
        case Outline::bean: return outside_bean(dx, dy);
        case Outline::bar: return box(bar_half_width, pad_edge).distance(x, y);
        case Outline::shoulder: return box(shoulder_half_width, dy < 0 ? 7.0f : pad_edge).distance(x, y);
        }
        return 0.0f;
    }
    float height(float x, float y) const override {
        const float s = std::clamp(-outside(x, y) / pad_edge, 0.0f, 1.0f);
        return pad_tall * float(1 - std::pow(1 - s, 2.4));
    }
    float legend(float x, float y) const override {
        return letters_.ink(x, y);
    }
    float tallest() const override {
        return pad_tall;
    }
    std::array<double, 3> plastic() const override {
        return button_.plastic;
    }
    std::array<double, 3> legend_colour() const override {
        return {button_.legend, button_.legend, button_.legend};
    }

private:
    static float letters_x(const ControllerButton &b) {
        return pad_middle + bean_outward * b.away_x;
    }
    static float letters_y(const ControllerButton &b) {
        return pad_middle + bean_outward * b.away_y;
    }
    // (a radius of pad_edge or more: a RoundedBox's distance inside goes no deeper than its radius)
    RoundedBox box(float half_width, float radius) const {
        return {pad_middle - half_width, pad_middle - button_.size, pad_middle + half_width, pad_middle + button_.size,
                radius};
    }
    // A thick arc round a point towards A, its ends round
    float outside_bean(float dx, float dy) const {
        // (from the arc's centre: along, away from A; across, along the arc either way alike)
        const float along = dx * button_.away_x + dy * button_.away_y + bean_arc - bean_outward;
        const float across = std::abs(dx * button_.away_y - dy * button_.away_x);
        const float length = std::sqrt(along * along + across * across);
        if (along >= length * bean_end_cos) {
            return std::abs(length - bean_arc) - button_.size;
        }
        const float ex = along - bean_arc * bean_end_cos, ey = across - bean_arc * bean_end_sin;
        return std::sqrt(ex * ex + ey * ey) - button_.size;
    }

    const ControllerButton &button_; // (one of controller_buttons)
    LetterText letters_;
};

std::unique_ptr<Shape> shape_of(std::string_view key_name, float width_u) {
    for (const ControllerButton &pad : controller_buttons) {
        if (pad.name == key_name) {
            return std::make_unique<PadFace>(pad);
        }
    }
    MouseButton button;
    if (mouse_button_of(key_name, button)) {
        return std::make_unique<Mouse>(button);
    }
    return std::make_unique<Key>(key_label_text(key_name), width_u);
}

} // namespace

std::string key_label_text(std::string_view key_name) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 30> named = {{
        {"Escape", "ESC"},       {"Space", "SPACE"},     {"Tab", "TAB"},           {"Return", "ENTER"},
        {"Keypad Enter", "ENTER"}, {"Backspace", "BKSP"}, {"Left Shift", "SHIFT"},  {"Right Shift", "SHIFT"},
        {"Left Ctrl", "CTRL"},   {"Right Ctrl", "CTRL"}, {"Left Alt", "ALT"},      {"Right Alt", "ALT"},
        {"Left GUI", "SUPER"},   {"Right GUI", "SUPER"}, {"CapsLock", "CAPS"},     {"Delete", "DEL"},
        {"Insert", "INS"},       {"Home", "HOME"},       {"End", "END"},           {"PageUp", "PGUP"},
        {"PageDown", "PGDN"},    {"Up", "\x18"},        {"Down", "\x19"},        {"Right", "\x1a"},
        {"Left", "\x1b"},       {"Mouse left", "LMB"},  {"Mouse right", "RMB"},   {"Mouse middle", "MMB"},
        {"Mouse 4", "M4"},       {"Mouse 5", "M5"},
    }};
    for (const auto &[name, text] : named) {
        if (name == key_name) {
            return std::string(text);
        }
    }
    // (the keypad's keys by their own: "Keypad 5" 5)
    constexpr std::string_view keypad = "Keypad ";
    if (key_name.substr(0, keypad.size()) == keypad) {
        key_name.remove_prefix(keypad.size());
    }
    std::string out;
    for (char c : key_name.substr(0, 5)) {
        out += char(std::toupper(uint8_t(c)));
    }
    return out;
}

float key_width_u(std::string_view key_name) {
    // (a US keyboard's ANSI widths, but Space: 3 U, not 6.25, so a hint with it still fits a line)
    static constexpr std::array<std::pair<std::string_view, float>, 14> widths = {{
        {"Tab", 1.5f},          {"CapsLock", 1.75f},   {"Backspace", 2.0f},  {"Return", 2.25f},
        {"Left Shift", 2.25f},  {"Right Shift", 2.75f}, {"Left Ctrl", 1.25f}, {"Right Ctrl", 1.25f},
        {"Left Alt", 1.25f},    {"Right Alt", 1.25f},   {"Left GUI", 1.25f},  {"Right GUI", 1.25f},
        {"Space", 3.0f},        {"Keypad 0", 2.0f},
    }};
    for (const auto &[name, width] : widths) {
        if (name == key_name) {
            return width;
        }
    }
    return 1.0f;
}


KeyDrawing::KeyDrawing(std::string_view key_name) : KeyDrawing(key_name, key_width_u(key_name)) {}

KeyDrawing::KeyDrawing(std::string_view key_name, float width_u)
    : shape_(shape_of(key_name, width_u)), width_u_(width_u) {}

KeyDrawing::~KeyDrawing() = default;
KeyDrawing::KeyDrawing(KeyDrawing &&) noexcept = default;
KeyDrawing &KeyDrawing::operator=(KeyDrawing &&) noexcept = default;

float KeyDrawing::width_u() const {
    return width_u_;
}

uint32_t KeyDrawing::texel(float x, float y, float width, float height, double &share) const {
    static const Lighting from = lighting(); // (the same for every picture)
    std::array<double, 3> sum{};
    double cover = 0, shadow = 0;
    for (uint32_t sy = 0; sy < draw_samples; sy++) {
        for (uint32_t sx = 0; sx < draw_samples; sx++) {
            float px = x + width * (sx + 0.5f) / draw_samples, py = y + height * (sy + 0.5f) / draw_samples;
            if (shape_->outside(px, py) <= 0) {
                std::array<double, 3> c = lit(*shape_, from, px, py);
                for (uint32_t i = 0; i < 3; i++) {
                    sum[i] += c[i];
                }
                cover++;
                continue;
            }
            float fade = std::clamp(1.0f - shape_->outside(px, py - shadow_dy) / shadow_soft, 0.0f, 1.0f);
            shadow += shadow_alpha * fade * fade;
        }
    }
    share = (cover + shadow) / (draw_samples * draw_samples);
    // (the shadow is black; beyond the shape and its shadow the colour is the plastic's, for a filter to blend toward)
    uint32_t out = 0;
    for (uint32_t i = 0; i < 3; i++) {
        out |= srgb_byte(cover + shadow > 0 ? sum[i] / (cover + shadow) : material.plastic) << (8 * i);
    }
    return out;
}

KeyPicture key_picture(std::string_view key_name, uint32_t scale) {
    const KeyDrawing key(key_name);
    KeyPicture out;
    out.width = uint32_t(std::ceil(key.width_u() * key_unit)) * scale;
    out.height = uint32_t(key_unit) * scale;
    out.texels.resize(size_t(out.width) * out.height);
    const float step = 1.0f / float(scale);
    for (uint32_t y = 0; y < out.height; y++) {
        for (uint32_t x = 0; x < out.width; x++) {
            double share = 0;
            uint32_t colour = key.texel(float(x) * step, float(y) * step, step, step, share);
            out.texels[size_t(y) * out.width + x] = colour | byte(255 * share) << 24;
        }
    }
    return out;
}

} // namespace pcr
