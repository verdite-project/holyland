#include "item_model.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <stdexcept>
#include <tuple>
#include <utility>

#include "gltf_read.hpp"
#include "little_endian.hpp"
#include "model_write.hpp"
#include "strips.hpp"
#include "texture_pack.hpp"

namespace port::map {
namespace {

using Vec3 = std::array<float, 3>;
using Turn = std::array<Vec3, 3>; // rows

constexpr Turn kNoTurn = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};

float dot(const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
Vec3 minus(const Vec3 &a, const Vec3 &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec3 turned(const Turn &t, const Vec3 &v) { return {dot(t[0], v), dot(t[1], v), dot(t[2], v)}; }
Vec3 scaled(const Vec3 &v, float by) { return {v[0] * by, v[1] * by, v[2] * by}; }
Vec3 unit(const Vec3 &v) {
    const float length = std::sqrt(dot(v, v));
    return length > 0 ? scaled(v, 1 / length) : Vec3{0, 0, -1};
}

Turn after(const Turn &second, const Turn &first) {
    Turn out{};
    for (std::size_t row = 0; row < 3; row++) {
        for (std::size_t column = 0; column < 3; column++) {
            out[row][column] = second[row][0] * first[0][column] + second[row][1] * first[1][column] + second[row][2] * first[2][column];
        }
    }
    return out;
}

// The turn that takes two directions at right angles to two others
Turn turn_between(const Vec3 &from_a, const Vec3 &from_b, const Vec3 &to_a, const Vec3 &to_b) {
    const std::array<Vec3, 3> from = {from_a, from_b, cross(from_a, from_b)}, to = {to_a, to_b, cross(to_a, to_b)};
    Turn out{};
    for (std::size_t row = 0; row < 3; row++) {
        for (std::size_t column = 0; column < 3; column++) {
            for (std::size_t i = 0; i < 3; i++) {
                out[row][column] += to[i][row] * from[i][column];
            }
        }
    }
    return out;
}

Vec3 any_across(const Vec3 &v) { return unit(cross(v, std::abs(v[1]) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0})); }

// The game's axes: x right, y down, z away from who looks at the front
constexpr Vec3 kForward = {0, 0, -1}, kUp = {0, -1, 0};

// ---- The texture: one picture of 256 x 128 with 256 colours, as all the disc's items have ---------------------------
constexpr std::uint32_t kWidth = 256, kHeight = 128;
constexpr std::size_t kPixels = std::size_t{kWidth} * kHeight, kColourBytes = 0x400;

// The places of the file's pictures in it: as many equal parts as are needed
struct Sheet {
    std::uint32_t columns = 1, rows = 1;

    explicit Sheet(std::size_t pictures) {
        while (std::size_t{columns} * rows < pictures) {
            (columns <= rows ? columns : rows) *= 2;
        }
    }
    std::uint32_t width() const { return kWidth / columns; }
    std::uint32_t height() const { return kHeight / rows; }
};
constexpr std::size_t kMostLooks = 32;

struct Texture {
    Picture picture{kWidth, kHeight, std::vector<std::uint8_t>(kPixels * 4, 255)};
    IndexedPicture indexed;
    bool clear = false; // some of it is see-through

    std::uint64_t tex0(std::uint32_t at, std::uint32_t colours_at) const {
        return std::uint64_t{at} | 4ULL << 14 | 0x13ULL << 20 | 8ULL << 26 | 7ULL << 30 | std::uint64_t{clear} << 34 |
               std::uint64_t{colours_at} << 37 | 4ULL << 61;
    }
    void write_pixels(Blob &out, std::size_t at) const { std::copy(indexed.pixels.begin(), indexed.pixels.end(), out.begin() + static_cast<std::ptrdiff_t>(at)); }
    void write_colours(Blob &out, std::size_t at) const {
        for (std::size_t i = 0; i < indexed.colours.size(); i++) {
            const Rgba &c = indexed.colours[i];
            put32(out, at + std::size_t{palette_place(static_cast<std::uint32_t>(i))} * 4,
                  c[0] | static_cast<std::uint32_t>(c[1]) << 8 | static_cast<std::uint32_t>(c[2]) << 16 | gs_alpha(c[3]) << 24);
        }
    }
};

// Where in the GS's memory the disc's items have theirs: the model in a hand, and the ones lying about
constexpr std::uint32_t kHeldAt = 0x3940, kLyingAt = 0x3B40, kColoursAt = 0x3EC0;

// One upload's 0x70 bytes before its image: a GIF packet of five registers, then the image's tag
constexpr std::size_t kUploadHead = 0x70;
void put_upload(Blob &out, std::size_t at, std::uint32_t to, std::uint32_t width64, std::uint32_t format, std::uint32_t width,
                std::uint32_t height, std::size_t image_bytes, bool last) {
    put64(out, at, 0x1000000000000005);
    put64(out, at + 8, 0xE);
    const std::array<std::array<std::uint64_t, 2>, 5> registers = {{
        {0xFFFFFFFF, 0x3F}, // the GS forgets the texture it has read
        {std::uint64_t{to} << 32 | std::uint64_t{width64} << 48 | std::uint64_t{format} << 56, 0x50},
        {0, 0x51},
        {width | std::uint64_t{height} << 32, 0x52},
        {0, 0x53},
    }};
    for (std::size_t i = 0; i < registers.size(); i++) {
        put64(out, at + 0x10 + i * 0x10, registers[i][0]);
        put64(out, at + 0x18 + i * 0x10, registers[i][1]);
    }
    put64(out, at + kUploadHead - 0x10, 0x0800000000000000 | (last ? 0x8000 : 0) | image_bytes / 16);
}

// A texture table with one chunk (decomp: TextureTableHeader): the pixels' upload and the colours'
Blob texture_table(const Texture &texture, std::uint32_t at) {
    constexpr std::size_t kChunk = 0x20, kFirst = 0x40, kSecond = kFirst + kUploadHead + kPixels,
                          kSize = kSecond + kUploadHead + kColourBytes;
    Blob out(kSize);
    put32(out, 0x00, static_cast<std::uint32_t>(kSize));
    put32(out, 0x04, 1);
    put32(out, 0x10, static_cast<std::uint32_t>(kChunk));
    constexpr std::uint32_t kQwords = (kSize - kChunk - 0x10) / 16;
    put32(out, kChunk, 0x70000000 | kQwords);              // the DMA's: the rest, then no more
    put32(out, kChunk + 0x1C, 0x51000000 | (kQwords - 1)); // the VIF's DIRECTHL
    put_upload(out, kFirst, at, 4, 0x13, kWidth, kHeight, kPixels, false);
    texture.write_pixels(out, kFirst + kUploadHead);
    put_upload(out, kSecond, kColoursAt, 1, 0, 16, 16, kColourBytes, true);
    texture.write_colours(out, kSecond + kUploadHead);
    return out;
}

// ---- A view's meshes -------------------------------------------------------------------------------------------------
struct Mesh {
    Blending blending = Blending::none;
    bool metal = false;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> triangles;
};
using View = std::vector<Mesh>;

struct Box {
    Vec3 low = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec3 high = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};

    explicit Box(const View &view) {
        for (const Mesh &mesh : view) {
            for (const Vertex &vertex : mesh.vertices) {
                for (std::size_t i = 0; i < 3; i++) {
                    low[i] = std::min(low[i], vertex.position[i]);
                    high[i] = std::max(high[i], vertex.position[i]);
                }
            }
        }
    }
    float size(std::size_t axis) const { return high[axis] - low[axis]; }
    float middle(std::size_t axis) const { return (low[axis] + high[axis]) / 2; }
};

View moved(View view, const Turn &turn, const Vec3 &then) {
    for (Mesh &mesh : view) {
        for (Vertex &vertex : mesh.vertices) {
            const Vec3 to = turned(turn, vertex.position);
            vertex.position = {to[0] + then[0], to[1] + then[1], to[2] + then[2]};
            vertex.normal = turned(turn, vertex.normal);
        }
    }
    return view;
}

// On the ground (y 0), its middle at the origin
View settled(const View &view, const Turn &turn) {
    View out = moved(view, turn, {});
    const Box box(out);
    return moved(std::move(out), kNoTurn, {-box.middle(0), -box.high[1], -box.middle(2)});
}

// ---- The menu's picture ------------------------------------------------------------------------------------------------
// Drawn here, as the disc's were by their makers: lit from the upper right, a little from above
class Painter {
public:
    explicit Painter(const Picture &texture)
        : texture_(texture), colour_(std::size_t{kSide} * kSide * 4), depth_(std::size_t{kSide} * kSide, std::numeric_limits<float>::max()) {}

    void draw(const View &view) {
        const Box box(view);
        constexpr float kFilled = 0.9F; // of the picture's sides
        const float scale = kFilled * kSide / std::max({box.size(0), box.size(1), 0.01F});
        for (const bool blended : {false, true}) {
            for (const Mesh &mesh : view) {
                if ((mesh.blending != Blending::none) != blended) {
                    continue;
                }
                for (std::size_t i = 0; i + 2 < mesh.triangles.size(); i += 3) {
                    std::array<Vertex, 3> t = {mesh.vertices[mesh.triangles[i]], mesh.vertices[mesh.triangles[i + 1]],
                                               mesh.vertices[mesh.triangles[i + 2]]};
                    for (Vertex &v : t) {
                        v.position = {(v.position[0] - box.middle(0)) * scale + kSide / 2.0F,
                                      (v.position[1] - box.middle(1)) * scale + kSide / 2.0F, v.position[2]};
                    }
                    draw_triangle(t, mesh.blending);
                }
            }
        }
    }

    // `width` x `height` pixels with the GS's alpha
    Blob pixels(std::uint32_t width, std::uint32_t height) const {
        Blob out(std::size_t{width} * height * 4);
        const std::uint32_t across = kSide / width, down = kSide / height;
        for (std::uint32_t y = 0; y < height; y++) {
            for (std::uint32_t x = 0; x < width; x++) {
                std::array<float, 4> sum{};
                for (std::uint32_t v = 0; v < down; v++) {
                    for (std::uint32_t u = 0; u < across; u++) {
                        const float *pixel = &colour_[(std::size_t{y * down + v} * kSide + std::size_t{x * across + u}) * 4];
                        for (std::size_t c = 0; c < 3; c++) {
                            sum[c] += pixel[c] * pixel[3];
                        }
                        sum[3] += pixel[3];
                    }
                }
                std::uint8_t *to = &out[(std::size_t{y} * width + x) * 4];
                for (std::size_t c = 0; c < 3 && sum[3] > 0; c++) {
                    to[c] = static_cast<std::uint8_t>(std::clamp(sum[c] / sum[3], 0.0F, 1.0F) * 255);
                }
                to[3] = static_cast<std::uint8_t>(std::lround(sum[3] / static_cast<float>(across * down) * 128));
            }
        }
        return out;
    }

private:
    static constexpr std::uint32_t kSide = 512;

    static float light(const std::array<Vertex, 3> &t, const Vec3 &weights) {
        const Vec3 toward = unit({0.45F, -0.6F, -0.66F});
        Vec3 normal{};
        for (std::size_t i = 0; i < 3; i++) {
            for (std::size_t axis = 0; axis < 3; axis++) {
                normal[axis] += t[i].normal[axis] * weights[i];
            }
        }
        normal = unit(normal);
        normal = normal[2] > 0 ? scaled(normal, -1) : normal; // (its back is seen too)
        return 0.5F + 0.65F * std::max(0.0F, dot(normal, toward));
    }

    void draw_triangle(const std::array<Vertex, 3> &t, Blending blending) {
        const Vec3 &a = t[0].position, &b = t[1].position, &c = t[2].position;
        const float area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
        if (std::abs(area) < 1e-6F) {
            return;
        }
        const auto pixel_range = [&](std::size_t axis) {
            const auto [low, high] = std::minmax({a[axis], b[axis], c[axis]});
            return std::pair{static_cast<std::uint32_t>(std::clamp(std::floor(low), 0.0F, kSide - 1.0F)),
                             static_cast<std::uint32_t>(std::clamp(std::ceil(high), 0.0F, kSide - 1.0F))};
        };
        const auto [left, right] = pixel_range(0);
        const auto [top, bottom] = pixel_range(1);
        for (std::uint32_t y = top; y <= bottom; y++) {
            for (std::uint32_t x = left; x <= right; x++) {
                const float px = static_cast<float>(x) + 0.5F, py = static_cast<float>(y) + 0.5F;
                const float of_b = ((px - a[0]) * (c[1] - a[1]) - (py - a[1]) * (c[0] - a[0])) / area;
                const float of_c = ((b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0])) / area;
                const Vec3 weights = {1 - of_b - of_c, of_b, of_c};
                if (weights[0] >= 0 && weights[1] >= 0 && weights[2] >= 0) {
                    draw_pixel(std::size_t{y} * kSide + x, t, weights, blending);
                }
            }
        }
    }

    std::array<float, 4> texture_at(float u, float v) const {
        const auto place = [](float at, std::uint32_t size) {
            return static_cast<std::size_t>(std::clamp((at - std::floor(at)) * static_cast<float>(size), 0.0F, static_cast<float>(size - 1)));
        };
        const std::uint8_t *pixel = &texture_.rgba[(place(v, texture_.height) * texture_.width + place(u, texture_.width)) * 4];
        return {static_cast<float>(pixel[0]) / 255, static_cast<float>(pixel[1]) / 255, static_cast<float>(pixel[2]) / 255,
                static_cast<float>(pixel[3]) / 255};
    }

    void draw_pixel(std::size_t pixel, const std::array<Vertex, 3> &t, const Vec3 &weights, Blending blending) {
        const auto mean = [&](auto value) { return value(t[0]) * weights[0] + value(t[1]) * weights[1] + value(t[2]) * weights[2]; };
        const float depth = mean([](const Vertex &v) { return v.position[2]; });
        if (depth >= depth_[pixel]) {
            return;
        }
        std::array<float, 4> colour = texture_at(mean([](const Vertex &v) { return v.uv[0]; }), mean([](const Vertex &v) { return v.uv[1]; }));
        const float lit = light(t, weights);
        for (std::size_t c = 0; c < 4; c++) {
            colour[c] *= mean([c](const Vertex &v) { return static_cast<float>(v.colour[c]) / 255; }) * (c < 3 ? lit : 1);
        }
        constexpr float kCutOut = 0.5F;
        if (blending == Blending::none && colour[3] < kCutOut) {
            return;
        }
        float *to = &colour_[pixel * 4];
        const float solid = blending == Blending::none ? 1 : colour[3];
        for (std::size_t c = 0; c < 3; c++) {
            to[c] = blending == Blending::added ? to[c] + colour[c] * solid : to[c] * (1 - solid) + colour[c] * solid;
        }
        to[3] = to[3] + solid * (1 - to[3]);
        if (blending == Blending::none) {
            depth_[pixel] = depth;
        }
    }

    const Picture &texture_;
    std::vector<float> colour_, depth_;
};

// ---- The menu's models (decomp: PoolPartFile) ------------------------------------------------------------------------
constexpr std::size_t kMenuPoints = 0x4F0; // the menu's work buffer has room for 0x500 points, and as many normals

template <typename Key> class Numbered { // each once, by the number it got
public:
    std::uint16_t number(const Key &key) {
        const auto [found, fresh] = numbers_.try_emplace(key, static_cast<std::uint16_t>(all_.size()));
        if (fresh) {
            all_.push_back(key);
        }
        return found->second;
    }
    const std::vector<Key> &all() const { return all_; }

private:
    std::map<Key, std::uint16_t> numbers_;
    std::vector<Key> all_;
};

struct DollPose {
    std::array<std::uint8_t, 0x30> bytes{}; // PoolPart's position, rotation and scale
};

constexpr DollPose kAsItIs = [] {
    DollPose pose;
    constexpr std::array<std::size_t, 5> kOnes = {3, 7, 8, 9, 10}; // which floats are 1
    for (const std::size_t i : kOnes) {
        pose.bytes[i * 4 + 2] = 0x80;
        pose.bytes[i * 4 + 3] = 0x3F;
    }
    pose.bytes[11 * 4 + 2] = 0x80;
    pose.bytes[11 * 4 + 3] = 0x3F;
    return pose;
}();

// The texture that follows a menu model: 0x20 bytes of head (decomp: TextureHeader), pixels, colours
struct MenuTexture {
    std::uint64_t tex0 = 0;
    Blob bytes;
};

// nullopt: more points than the menu has room for
std::optional<Blob> menu_model(const View &view, const DollPose &pose, const MenuTexture &texture) {
    constexpr std::size_t kHead = 0x10, kPart = kHead, kPose = kPart + 0x10, kCounts = kPose + 0x30, kStrips = 0x60;
    constexpr std::size_t kLongest = 60;
    Numbered<Vec3> points, normals;
    Blob strips;
    std::uint16_t strip_count = 0;
    for (const Mesh &mesh : view) {
        for (const Strip &strip : make_strips(mesh.triangles, kLongest)) {
            std::size_t at = strips.size();
            strips.resize(at + 0x20 + strip.size() * 0x20);
            put16(strips, at, static_cast<std::uint16_t>(strip.size()));
            put16(strips, at + 4, mesh.blending == Blending::added ? 0x8048 : 0x8044); // ALPHA_2
            put16(strips, at + 6, mesh.blending == Blending::none ? 0x1C : 0x5C);      // PRIM: a shaded, textured strip
            put64(strips, at + 8, texture.tex0);
            put64(strips, at + 0x18, 0x60);
            at += 0x20;
            for (const std::uint32_t index : strip) {
                const Vertex &vertex = mesh.vertices[index];
                put16(strips, at, points.number(vertex.position));
                put16(strips, at + 2, normals.number(vertex.normal));
                put_float(strips, at + 8, vertex.uv[0]);
                put_float(strips, at + 12, vertex.uv[1]);
                for (std::size_t c = 0; c < 4; c++) {
                    put_float(strips, at + 16 + c * 4, static_cast<float>(vertex.colour[c]) * 128 / 255);
                }
                at += 0x20;
            }
            strip_count++;
        }
    }
    if (points.all().size() > kMenuPoints || normals.all().size() > kMenuPoints) {
        return std::nullopt;
    }
    Blob out(kPart + kStrips);
    out.insert(out.end(), strips.begin(), strips.end());
    const auto put_vectors = [&out](const std::vector<Vec3> &vectors) {
        const std::size_t at = out.size();
        out.resize(at + vectors.size() * 0x10);
        for (std::size_t i = 0; i < vectors.size(); i++) {
            for (std::size_t axis = 0; axis < 3; axis++) {
                put_float(out, at + i * 0x10 + axis * 4, vectors[i][axis]);
            }
            put_float(out, at + i * 0x10 + 12, 1);
        }
        return static_cast<std::uint32_t>(at - kPart);
    };
    const std::uint32_t points_at = put_vectors(points.all()), normals_at = put_vectors(normals.all());
    const auto part_size = static_cast<std::uint32_t>(out.size() - kPart);
    put32(out, 0x00, part_size);
    put32(out, 0x04, static_cast<std::uint32_t>(kPart));
    put32(out, 0x08, static_cast<std::uint32_t>(texture.bytes.size()));
    put32(out, 0x0C, static_cast<std::uint32_t>(out.size()));
    put32(out, kPart, part_size);
    put32(out, kPart + 4, 0x101);
    put32(out, kPart + 8, 1);
    std::copy(pose.bytes.begin(), pose.bytes.end(), out.begin() + kPose);
    put16(out, kCounts, strip_count);
    put32(out, kCounts + 0x04, static_cast<std::uint32_t>(kStrips));
    put16(out, kCounts + 0x08, static_cast<std::uint16_t>(points.all().size()));
    put32(out, kCounts + 0x0C, points_at);
    put16(out, kCounts + 0x10, static_cast<std::uint16_t>(normals.all().size()));
    put32(out, kCounts + 0x14, normals_at);
    put32(out, kCounts + 0x1C, 0xFFFFFFFF);
    out.insert(out.end(), texture.bytes.begin(), texture.bytes.end());
    return out;
}

// ---- The model in the hand (decomp: ModelFile, ModelWideData) --------------------------------------------------------
constexpr std::size_t kBladeBone = 4; // of the disc's weapons in one piece, the part they all hang on
constexpr std::size_t kBones = 0x10, kBone = 0x10, kFileParts = 0x210, kFilePart = 0x10;

struct Blade {
    Vec3 start{}, end{};
};

void put_wide_block(Blob &out, const Mesh &mesh, std::uint64_t tex0, const std::vector<std::pair<std::uint32_t, bool>> &corners, bool first) {
    constexpr std::size_t kHead = 0xB0, kVertex = 0x40;
    constexpr std::uint64_t kShine = 0x8007CC05DD30BC40, // the light on metal, of item_arm/arm_phong.tx2
                            kTwoRegisters = 0x1000000000008002;
    const std::size_t at = out.size(), size = kHead + corners.size() * kVertex + 0x10;
    const auto count = static_cast<std::uint32_t>(corners.size());
    out.resize(at + size);
    put32(out, at, 0x10000000 | static_cast<std::uint32_t>(size / 16 - 1));
    put32(out, at + 0x1C, 0x6C06C0A0);
    put64(out, at + 0x20, kTwoRegisters);
    put64(out, at + 0x28, 0xE);
    put64(out, at + 0x30, tex0);
    put64(out, at + 0x38, 0x06);
    put64(out, at + 0x40, 0x60);
    put64(out, at + 0x48, 0x14);
    if (mesh.metal) {
        put64(out, at + 0x50, kTwoRegisters);
        put64(out, at + 0x58, 0xE);
        put64(out, at + 0x60, kShine);
        put64(out, at + 0x68, 0x07);
        put64(out, at + 0x70, 0x60);
        put64(out, at + 0x78, 0x15);
    }
    put32(out, at + 0x8C, 0x6C00C000 | (count * 4 + 2) << 16);
    put32(out, at + 0x90, 0x8000 | count);
    put32(out, at + 0x94, 0x303E4000);
    put64(out, at + 0x98, 0x412);
    put32(out, at + 0xA0, 0x8000 | count);
    put32(out, at + 0xA4, 0x313E4000);
    put64(out, at + 0xA8, 0x412);
    for (std::size_t i = 0; i < corners.size(); i++) {
        const Vertex &vertex = mesh.vertices[corners[i].first];
        const std::size_t to = at + kHead + i * kVertex;
        for (std::size_t axis = 0; axis < 3; axis++) {
            put_float(out, to + axis * 4, vertex.position[axis]);
            put_float(out, to + 0x10 + axis * 4, vertex.normal[axis]);
        }
        put_float(out, to + 0x0C, 1);
        put32(out, to + 0x1C, corners[i].second ? 0x8000 : 0);
        put_float(out, to + 0x20, vertex.uv[0]);
        put_float(out, to + 0x24, vertex.uv[1]);
        put_float(out, to + 0x28, 1);
        for (std::size_t c = 0; c < 4; c++) {
            put_float(out, to + 0x30 + c * 4, static_cast<float>(vertex.colour[c]) * 128 / 255);
        }
    }
    put32(out, at + size - 4, first ? 0x15000280 : 0x17000000);
}

// How many blocks it made
std::uint16_t put_wide_blocks(Blob &out, const View &view, std::uint64_t tex0) {
    constexpr std::size_t kBlockVertices = 26;
    std::uint16_t blocks = 0;
    for (const Mesh &mesh : view) {
        std::vector<std::pair<std::uint32_t, bool>> corners; // the vertex, and that no triangle ends with it
        const auto finish = [&] {
            if (!corners.empty()) {
                put_wide_block(out, mesh, tex0, corners, blocks == 0);
                corners.clear();
                blocks++;
            }
        };
        for (const Strip &strip : make_strips(mesh.triangles, kBlockVertices)) {
            if (corners.size() + strip.size() > kBlockVertices) {
                finish();
            }
            for (std::size_t i = 0; i < strip.size(); i++) {
                corners.emplace_back(strip[i], i < 2);
            }
        }
        finish();
    }
    return blocks;
}

// The bytes of part `index`'s blocks, empty when it has none; nullopt: not in the file
std::optional<Bytes> blocks_of_part(Bytes model, std::size_t index) {
    const std::size_t part = kFileParts + index * kFilePart, start = get32(model, part);
    std::size_t at = start;
    for (std::size_t i = 0; i < get16(model, part + 4); i++) {
        if (at > model.size() || model.size() - at < 0x10) {
            return std::nullopt;
        }
        at += (std::size_t{get16(model, at)} + 1) * 16;
    }
    return start <= at && at <= model.size() ? std::optional(model.subspan(start, at - start)) : std::nullopt;
}

void put_bone(Blob &model, std::size_t bone, const Vec3 &at) {
    for (std::size_t axis = 0; axis < 3; axis++) {
        put_float(model, kBones + bone * kBone + axis * 4, at[axis]);
    }
    model[kBones + bone * kBone + 12] = kBladeBone;
}

// Another weapon's model with this view instead of its meshes
std::optional<Blob> with_view(Bytes like, const View &view, const Blade &blade, std::uint64_t tex0) {
    const std::size_t parts = like.size() >= kFileParts ? get16(like, 4) : 0;
    if (parts <= kBladeBone || like.size() < kFileParts + parts * kFilePart || get16(like, kFileParts + kBladeBone * kFilePart + 4) == 0) {
        return std::nullopt;
    }
    Blob out(like.begin(), like.begin() + static_cast<std::ptrdiff_t>(kFileParts + parts * kFilePart));
    for (std::size_t i = 0; i < parts; i++) {
        const std::size_t part = kFileParts + i * kFilePart;
        std::uint16_t blocks = 0;
        const auto at = static_cast<std::uint32_t>(out.size());
        if (i == kBladeBone) {
            blocks = put_wide_blocks(out, view, tex0);
        } else if (i + 1 == parts) { // (the last is three points in one place, which the game's are ended with)
            const std::optional<Bytes> last = blocks_of_part(like, i);
            if (!last) {
                return std::nullopt;
            }
            out.insert(out.end(), last->begin(), last->end());
            blocks = get16(like, part + 4);
        }
        put32(out, part, at);
        put16(out, part + 4, blocks);
    }
    put32(out, 0, static_cast<std::uint32_t>(out.size()));
    // what cuts (0, 1), and the streak it leaves (30, 31): from the pommel to a little past the tip
    constexpr float kPastTip_cm = 21;
    put_bone(out, 0, blade.start);
    put_bone(out, 1, blade.end);
    put_bone(out, 30, {blade.start[0], blade.start[1], Box(view).high[2]});
    put_bone(out, 31, {blade.end[0], blade.end[1], blade.end[2] - kPastTip_cm});
    return out;
}

// What is wrong with a file. Thrown and caught in this file only.
struct Wrong : std::runtime_error {
    using std::runtime_error::runtime_error;
};

const Marker *marker(const Geometry &geometry, const char *name) {
    const auto found = std::find_if(geometry.markers.begin(), geometry.markers.end(), [&](const Marker &m) { return m.name == name; });
    return found != geometry.markers.end() ? &*found : nullptr;
}

// ---- The file's pictures put on the sheet -----------------------------------------------------------------------------
// A picture as a material shows it: the one of one colour goes into the texture, since the model in the hand is drawn
// without the points' colours
struct Look {
    int picture = -1; // -1: none, which is white
    Rgba colour = {255, 255, 255, 255};
    bool operator==(const Look &) const = default;
};

Look look_of(const Surface &surface) {
    const bool one_colour = !surface.vertices.empty() &&
                            std::all_of(surface.vertices.begin(), surface.vertices.end(),
                                        [&](const Vertex &v) { return v.colour == surface.vertices[0].colour; });
    return one_colour ? Look{surface.picture, surface.vertices[0].colour} : Look{surface.picture};
}

void draw_look(Picture &to, const Look &look, const Models &models, std::size_t left, std::size_t top, const Sheet &sheet) {
    Picture picture{sheet.width(), sheet.height(), std::vector<std::uint8_t>(std::size_t{sheet.width()} * sheet.height() * 4, 255)};
    if (look.picture >= 0) {
        picture = scaled_picture(models.pictures[static_cast<std::size_t>(look.picture)], sheet.width(), sheet.height());
    }
    for (std::size_t y = 0; y < sheet.height(); y++) {
        for (std::size_t x = 0; x < sheet.width(); x++) {
            for (std::size_t c = 0; c < 4; c++) {
                to.rgba[((top + y) * kWidth + left + x) * 4 + c] =
                    static_cast<std::uint8_t>(picture.rgba[(y * sheet.width() + x) * 4 + c] * look.colour[c] / 255);
            }
        }
    }
}

// Fills the texture, and moves the meshes' texture coordinates to where their look is
Texture make_texture(Models &models) {
    std::vector<Look> looks;
    for (const Model &model : models.models) {
        for (const Surface &surface : model.surfaces) {
            const Look look = look_of(surface);
            if (std::find(looks.begin(), looks.end(), look) == looks.end()) {
                looks.push_back(look);
            }
        }
    }
    if (looks.size() > kMostLooks) {
        throw Wrong(std::to_string(looks.size()) + " textures and colours, and an item may have " + std::to_string(kMostLooks));
    }
    const Sheet sheet(looks.size());
    Texture out;
    for (std::size_t i = 0; i < looks.size(); i++) {
        draw_look(out.picture, looks[i], models, i % sheet.columns * sheet.width(), i / sheet.columns * sheet.height(), sheet);
    }
    out.indexed = with_256_colours(out.picture);
    out.clear = std::any_of(out.indexed.colours.begin(), out.indexed.colours.end(), [](const Rgba &c) { return c[3] < 255; });
    const std::array<float, 2> size = {1.0F / static_cast<float>(sheet.columns), 1.0F / static_cast<float>(sheet.rows)};
    const std::array<float, 2> edge = {0.5F / static_cast<float>(sheet.width()), 0.5F / static_cast<float>(sheet.height())};
    for (Model &model : models.models) {
        for (Surface &surface : model.surfaces) {
            const Look look = look_of(surface);
            const auto place = static_cast<std::size_t>(std::find(looks.begin(), looks.end(), look) - looks.begin());
            const std::size_t column = place % sheet.columns, row = place / sheet.columns;
            const std::array<float, 2> corner = {static_cast<float>(column), static_cast<float>(row)};
            for (Vertex &vertex : surface.vertices) {
                for (std::size_t i = 0; i < 2 && looks.size() > 1; i++) { // (a picture cannot repeat beside others)
                    vertex.uv[i] = (corner[i] + std::clamp(vertex.uv[i], edge[i], 1 - edge[i])) * size[i];
                }
                if (look.colour != Rgba{255, 255, 255, 255}) {
                    vertex.colour = {255, 255, 255, 255}; // (it is in the texture)
                }
            }
        }
    }
    return out;
}

// The meshes in the nodes called `name`, or those in none of the views' nodes
constexpr std::array<const char *, 3> kViewNames = {"Lying", "Menu", "Doll"};

View view_of(const Geometry &geometry, const char *name) {
    const auto is_in = [](const std::string &path, const char *node) { return path.find("/" + std::string(node) + "/") != std::string::npos; };
    View out;
    for (std::size_t i = 0; i < geometry.models.models.size(); i++) {
        const std::string &path = geometry.inside[i];
        const bool wanted = name != nullptr ? is_in(path, name)
                                            : std::none_of(kViewNames.begin(), kViewNames.end(), [&](const char *view) { return is_in(path, view); });
        for (const Surface &surface : geometry.models.models[i].surfaces) {
            if (wanted && !surface.triangles.empty()) {
                out.push_back({surface.blending, surface.metal, surface.vertices, surface.triangles});
            }
        }
    }
    std::size_t triangles = 0;
    for (const Mesh &mesh : out) {
        triangles += mesh.triangles.size() / 3;
    }
    if (triangles > kItemTriangles) {
        throw Wrong(std::to_string(triangles) + " triangles, and an item may have " + std::to_string(kItemTriangles));
    }
    return out;
}

// A weapon as the game holds it: the hand at the origin, the blade along -z
std::pair<View, Blade> as_held(const Geometry &geometry, View view) {
    const Marker *grip = marker(geometry, "Grip"), *start = marker(geometry, "EdgeStart"), *end = marker(geometry, "EdgeEnd");
    const Vec3 hand = grip != nullptr ? grip->position : Vec3{};
    Turn turn = kNoTurn;
    if (start != nullptr && end != nullptr) {
        const Vec3 along = unit(minus(end->position, start->position)), across = cross(along, kForward);
        const bool straight = dot(across, across) < 1e-8F;
        const Vec3 about = straight ? any_across(kForward) : unit(across);
        turn = straight && dot(along, kForward) > 0 ? kNoTurn : turn_between(along, about, kForward, about);
    }
    view = moved(std::move(view), turn, scaled(turned(turn, hand), -1));
    const Box box(view);
    Blade blade = {{box.middle(0), box.middle(1), std::min(0.0F, box.high[2])}, {box.middle(0), box.middle(1), box.low[2]}};
    if (start != nullptr && end != nullptr) {
        blade = {turned(turn, minus(start->position, hand)), turned(turn, minus(end->position, hand))};
    }
    return {std::move(view), blade};
}

} // namespace

struct ItemModel::Parts {
    ItemShape shape = ItemShape::thing;
    Texture texture;
    View main, lying, menu, doll; // the last three empty: the main one
    Blade blade;

    // Flat on the ground: a weapon on the wider side of its blade, a shield on its back
    Turn laid() const {
        constexpr Turn kOnItsSide = {{{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}}, kOnItsBack = {{{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}};
        if (shape == ItemShape::shield) {
            return kOnItsBack;
        }
        const Box box(main);
        return shape == ItemShape::weapon && box.size(1) > box.size(0) ? kOnItsSide : kNoTurn;
    }

    // As the menu's pictures show things: from the front, a little to one side and from above; a weapon's point up and to
    // the right
    Turn shown() const {
        const auto about = [](std::size_t axis, float angle) {
            Turn out = kNoTurn;
            const std::size_t a = (axis + 1) % 3, b = (axis + 2) % 3;
            out[a][a] = out[b][b] = std::cos(angle);
            out[a][b] = -std::sin(angle);
            out[b][a] = std::sin(angle);
            return out;
        };
        if (shape == ItemShape::weapon && menu.empty()) {
            const Turn flat_to_us = turn_between(kForward, kUp, unit({0.5F, -0.87F, 0}), {0, 0, -1});
            return after(about(1, 0.35F), after(flat_to_us, laid()));
        }
        return after(about(0, 0.35F), about(1, 0.5F));
    }
};

ItemModel::ItemModel(std::unique_ptr<Parts> parts) : parts_(std::move(parts)) {}
ItemModel::ItemModel(ItemModel &&) noexcept = default;
ItemModel &ItemModel::operator=(ItemModel &&) noexcept = default;
ItemModel::~ItemModel() = default;

std::optional<ItemModel> ItemModel::read(Bytes glb, ItemShape shape, std::string *error) {
    const auto fail = [error](const std::string &what) {
        if (error != nullptr) {
            *error = what;
        }
        return std::nullopt;
    };
    std::string wrong;
    std::optional<Geometry> geometry = read_glb(glb, &wrong);
    if (!geometry) {
        return fail(wrong);
    }
    try {
        auto parts = std::make_unique<Parts>();
        parts->shape = shape;
        parts->texture = make_texture(geometry->models);
        parts->main = view_of(*geometry, nullptr);
        parts->lying = view_of(*geometry, "Lying");
        parts->menu = view_of(*geometry, "Menu");
        parts->doll = view_of(*geometry, "Doll");
        if (parts->main.empty()) {
            return fail("there is no mesh in it");
        }
        if (shape == ItemShape::weapon) {
            std::tie(parts->main, parts->blade) = as_held(*geometry, std::move(parts->main));
        }
        const Box box(parts->main);
        constexpr float kLargest_cm = 1000;
        if (std::max({box.size(0), box.size(1), box.size(2)}) > kLargest_cm) {
            return fail("it is over 10 metres large: glTF's unit is the metre");
        }
        return ItemModel(std::move(parts));
    } catch (const Wrong &what) {
        return fail(what.what());
    }
}

TexturedModel ItemModel::lying() const {
    const View view = settled(parts_->lying.empty() ? parts_->main : parts_->lying, parts_->lying.empty() ? parts_->laid() : kNoTurn);
    const std::uint64_t tex0 = parts_->texture.tex0(kLyingAt, kColoursAt);
    std::vector<ModelSurface> surfaces;
    surfaces.reserve(view.size());
    for (const Mesh &mesh : view) {
        surfaces.push_back({tex0, mesh.blending, mesh.vertices, mesh.triangles});
    }
    return {write_model(surfaces, kFarEdge_cm).value_or(Blob{}), texture_table(parts_->texture, kLyingAt)};
}

Blob ItemModel::menu_picture() const {
    Painter painter(parts_->texture.picture);
    painter.draw(moved(parts_->menu.empty() ? parts_->main : parts_->menu, parts_->shown(), {}));
    constexpr std::size_t kHead = 0x20;
    MenuTexture texture;
    texture.tex0 = 4ULL << 14 | 8ULL << 26 | 7ULL << 30 | 1ULL << 34;
    texture.bytes.resize(kHead);
    put32(texture.bytes, 0, static_cast<std::uint32_t>(kHead + kPixels * 4));
    put32(texture.bytes, 8, 1);
    put64(texture.bytes, 0x10, texture.tex0);
    const Blob pixels = painter.pixels(kWidth, kHeight);
    texture.bytes.insert(texture.bytes.end(), pixels.begin(), pixels.end());

    constexpr float kHalf = 40; // the size of the disc's
    Mesh square;
    square.blending = Blending::mixed;
    for (const auto &[x, y] : {std::pair{0.0F, 0.0F}, {0.0F, 1.0F}, {1.0F, 0.0F}, {1.0F, 1.0F}}) {
        square.vertices.push_back({{(x * 2 - 1) * kHalf, (y * 2 - 1) * kHalf, 0}, {0, 0, -1}, {x, y}, {254, 254, 254, 255}});
    }
    square.triangles = {0, 1, 2, 1, 2, 3};
    return menu_model({square}, kAsItIs, texture).value_or(Blob{});
}

std::optional<Blob> ItemModel::held(Bytes like) const {
    constexpr std::size_t kHead = 0x40, kRoom = 0x30000; // (Player_LoadArmModels' buffer)
    if (parts_->shape != ItemShape::weapon || like.size() < kHead) {
        return std::nullopt;
    }
    const std::size_t model_size = get32(like, 0x04), motion_size = get32(like, 0x08), model_at = get32(like, 0x18), motion_at = get32(like, 0x1C);
    if (model_at > like.size() || model_size > like.size() - model_at || motion_at > like.size() || motion_size > like.size() - motion_at) {
        return std::nullopt;
    }
    const std::optional<Blob> model = with_view(like.subspan(model_at, model_size), parts_->main, parts_->blade,
                                                parts_->texture.tex0(kHeldAt, kColoursAt));
    if (!model) {
        return std::nullopt;
    }
    const Blob textures = texture_table(parts_->texture, kHeldAt);
    const Bytes motion = like.subspan(motion_at, motion_size);
    Blob out(kHead);
    const auto put_part = [&out](std::size_t size_at, std::size_t offset_at, Bytes part) {
        put32(out, size_at, static_cast<std::uint32_t>(part.size()));
        put32(out, offset_at, static_cast<std::uint32_t>(out.size()));
        out.insert(out.end(), part.begin(), part.end());
    };
    put_part(0x00, 0x14, textures);
    put_part(0x04, 0x18, *model);
    put_part(0x08, 0x1C, motion);
    return out.size() <= kRoom ? std::optional(std::move(out)) : std::nullopt;
}

std::optional<Blob> ItemModel::on_doll(Bytes like) const {
    constexpr std::size_t kPoseAt = 0x20;
    DollPose pose;
    if (like.size() < kPoseAt + pose.bytes.size() || (parts_->shape == ItemShape::thing && parts_->doll.empty())) {
        return std::nullopt;
    }
    std::copy_n(like.begin() + kPoseAt, pose.bytes.size(), pose.bytes.begin());
    constexpr Turn kFrontOutward = {{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}}; // a shield on the left arm
    const bool turn = parts_->shape == ItemShape::shield && parts_->doll.empty();
    MenuTexture texture;
    texture.tex0 = parts_->texture.tex0(kHeldAt, kColoursAt);
    texture.bytes.resize(0x20 + kPixels + kColourBytes);
    put32(texture.bytes, 0, static_cast<std::uint32_t>(texture.bytes.size()));
    put32(texture.bytes, 4, static_cast<std::uint32_t>(kPixels));
    put32(texture.bytes, 8, 1);
    put64(texture.bytes, 0x10, texture.tex0);
    put64(texture.bytes, 0x18, 0x60);
    parts_->texture.write_pixels(texture.bytes, 0x20);
    parts_->texture.write_colours(texture.bytes, 0x20 + kPixels);
    return menu_model(moved(parts_->doll.empty() ? parts_->main : parts_->doll, turn ? kFrontOutward : kNoTurn, {}), pose, texture);
}

} // namespace port::map
