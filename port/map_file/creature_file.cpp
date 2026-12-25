#include "creature_file.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <cmath>
#include <map>
#include <stdexcept>
#include <tuple>

#include "little_endian.hpp"
#include "strips.hpp"
#include "texture_pack.hpp"

namespace port::map {
namespace {

// BodySurface::shine's: TEX0 of the second context (each of 128 by 128 at 8 bits a pixel, colours from 0x3E60)
constexpr std::array<std::uint64_t, BodySurface::kShines> kShines = {0x8007CC05DD30BC40, 0x8007CC85DD30BC80, 0x8007CD05DD30BCC0,
                                                                     0x8007CD85DD30BD00};

// What is wrong with a file. Thrown and caught in this file only.
struct Wrong : std::runtime_error {
    using std::runtime_error::runtime_error;
};

constexpr std::size_t kHead = 0x20, kQword = 16;
// the header's words
constexpr std::size_t kModelAt = 0x04, kMotionsAt = 0x08, kTexturesAt = 0x0C, kPosedAt = 0x10, kSoundHeadAt = 0x14,
                      kSoundDataAt = 0x18, kSoundDataSize = 0x1C, kSoundHeadSize = 0x00;
// ModelFile
constexpr std::size_t kPoints = 0x10, kPoint = 0x10, kParts = 0x210, kPart = 0x10;
constexpr std::uint8_t kNoPart = 0xFF;
// a block of vertices (ModelWideData): its head, then 0x40 bytes a vertex, then the VIF's last quadword
constexpr std::size_t kBlockHead = 0xB0, kVertex = 0x40, kBlockVertices = 26;
constexpr std::uint32_t kNoTriangle = 0x8000;
// MotionData
constexpr std::size_t kMotionHead = 0x10, kLevel = 0x10, kKey = 0x12, kVector = 12;

std::size_t aligned(std::size_t at, std::size_t to) { return (at + to - 1) / to * to; }

// The file's bytes, every read checked
class In {
public:
    explicit In(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    Bytes at(std::size_t offset, std::size_t size) const {
        if (offset > bytes_.size() || size > bytes_.size() - offset) {
            throw Wrong("it is cut short, or a part of it points outside it");
        }
        return bytes_.subspan(offset, size);
    }
    std::size_t size() const { return bytes_.size(); }

private:
    std::span<const std::uint8_t> bytes_;
};

Vec3 get_vec3(Bytes b, std::size_t at) { return {get_float(b, at), get_float(b, at + 4), get_float(b, at + 8)}; }
void put_vec3(Blob &b, std::size_t at, const Vec3 &v) {
    for (std::size_t i = 0; i < 3; i++) {
        put_float(b, at + i * 4, v[i]);
    }
}

std::uint8_t gs_colour_to_255(float gs) { return static_cast<std::uint8_t>(std::clamp(std::lround(gs * 255.0F / 128.0F), 0L, 255L)); }
float colour_to_gs(std::uint8_t colour) { return static_cast<float>(colour) * 128.0F / 255.0F; }

// ---- Reading -------------------------------------------------------------------------------------------------------
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> chr) : in_(chr) {
        const Bytes head = in_.at(0, kHead);
        model_ = get32(head, kModelAt);
        motions_ = get32(head, kMotionsAt);
        textures_ = get32(head, kTexturesAt);
    }

    Creature read() {
        Creature out;
        read_textures();
        read_model(out);
        read_motions(out);
        return out;
    }

private:
    void read_textures() {
        const Bytes head = in_.at(textures_, kQword);
        const std::size_t count = get32(head, 4);
        for (std::size_t i = 0; i < count; i++) {
            const std::size_t at = textures_ + get32(in_.at(textures_ + kQword * (i + 1), kQword), 0);
            const std::size_t size = std::size_t{get16(in_.at(at, kQword), 0)} * kQword;
            memory_.upload_packet(in_.at(at + kQword, size));
        }
    }

    void read_model(Creature &out) {
        const Bytes head = in_.at(model_, kParts);
        const std::size_t parts = get16(head, 4);
        if (parts == 0 || parts > Creature::kMostParts) {
            throw Wrong(std::to_string(parts) + " parts, and the game has room for 1 to " + std::to_string(Creature::kMostParts));
        }
        for (std::size_t i = 0; i < Creature::kPoints; i++) {
            const std::uint8_t part = head[kPoints + i * kPoint + 12];
            out.points[i] = {part == kNoPart ? -1 : part, get_vec3(head, kPoints + i * kPoint)};
        }
        out.parts.resize(parts);
        out.slot_parts.fill(kNoPart);
        const Bytes table = in_.at(model_ + kParts, parts * kPart);
        for (std::size_t i = 0; i < parts; i++) {
            const std::uint8_t slot = table[i * kPart + 6];
            const auto seam = static_cast<std::int8_t>(table[i * kPart + 7]);
            out.parts[i].seam = seam >= 0 && static_cast<std::size_t>(seam) < parts ? seam : -1;
            if (slot >= 1 && slot <= 3) {
                out.slot_parts[slot - 1U] = static_cast<std::uint8_t>(i);
            }
            std::size_t at = model_ + get32(table, i * kPart);
            for (std::size_t block = 0; block < get16(table, i * kPart + 4); block++) {
                at += read_block(out, static_cast<int>(i), at);
            }
        }
    }

    // Returns the block's size
    std::size_t read_block(Creature &out, int part, std::size_t at) {
        const Bytes head = in_.at(at, kBlockHead);
        const std::size_t size = (std::size_t{get16(head, 0)} + 1) * kQword, count = get32(head, 0x90) & 0x7FFF;
        if (size < kBlockHead + count * kVertex) {
            throw Wrong("a block of vertices longer than it says");
        }
        const Bytes vertices = in_.at(at + kBlockHead, count * kVertex);
        constexpr std::uint32_t kEndBlock = 0x30324000; // (put_end_block's: three points in one place, untextured)
        if (count == 3 && get32(head, 0x94) == kEndBlock && get_vec3(vertices, 0) == Vec3{} && get_vec3(vertices, kVertex) == Vec3{}) {
            return size;
        }
        constexpr std::uint32_t kTextured = 1U << 19; // (PRIM's TME, in the GIF tag's high word)
        const auto shine = std::find(kShines.begin(), kShines.end(), get64(head, 0x60)); // (none: 0x50 to 0x80 are 0)
        BodySurface &surface = surface_for(out, part, (get32(head, 0x94) & kTextured) != 0 ? get64(head, 0x30) : 0,
                                           shine != kShines.end() ? static_cast<int>(shine - kShines.begin()) : -1);
        for (std::size_t i = 0; i < count; i++) {
            const Bytes v = vertices.subspan(i * kVertex, kVertex);
            BodyVertex vertex;
            vertex.vertex.position = get_vec3(v, 0x00);
            vertex.vertex.normal = get_vec3(v, 0x10);
            vertex.vertex.uv = {get_float(v, 0x20), get_float(v, 0x24)};
            for (std::size_t c = 0; c < 4; c++) {
                vertex.vertex.colour[c] = gs_colour_to_255(get_float(v, 0x30 + c * 4));
            }
            vertex.on_parent = get32(v, 0x2C) != 0;
            const auto index = static_cast<std::uint32_t>(surface.vertices.size());
            surface.vertices.push_back(vertex);
            if (i >= 2 && (get32(v, 0x1C) & kNoTriangle) == 0) {
                surface.triangles.insert(surface.triangles.end(), {index - 2, index - 1, index});
            }
        }
        return size;
    }

    BodySurface &surface_for(Creature &out, int part, std::uint64_t tex0, int shine) {
        const int picture = tex0 != 0 ? picture_for(out, tex0) : -1;
        const auto same = std::find_if(out.surfaces.begin(), out.surfaces.end(),
                                       [&](const BodySurface &s) { return s.part == part && s.picture == picture && s.shine == shine; });
        if (same != out.surfaces.end()) {
            return *same;
        }
        BodySurface surface;
        surface.part = part;
        surface.picture = picture;
        surface.shine = shine;
        out.surfaces.push_back(std::move(surface));
        return out.surfaces.back();
    }

    int picture_for(Creature &out, std::uint64_t tex0) {
        const auto [found, fresh] = pictures_.try_emplace(tex0, -1);
        if (fresh) {
            Picture picture = memory_.picture(tex0);
            if (!picture.rgba.empty()) {
                out.pictures.push_back(std::move(picture));
                found->second = static_cast<int>(out.pictures.size()) - 1;
            }
        }
        return found->second;
    }

    void read_motions(Creature &out) {
        const std::size_t count = get32(in_.at(motions_, kQword), 4);
        if (count == 0 || count > Creature::kMostMotions) {
            throw Wrong(std::to_string(count) + " motions, and the game has room for 1 to " + std::to_string(Creature::kMostMotions));
        }
        std::size_t at = motions_ + kQword + count * kQword;
        for (std::size_t i = 0; i < count; i++) {
            const std::size_t size = get32(in_.at(at, 4), 0);
            if (size < kMotionHead) {
                throw Wrong("a motion of no size");
            }
            out.motions.push_back(read_motion(out, at, size, i));
            at += size;
        }
        // the tree is the motions': the first's
        const std::vector<std::uint8_t> &tree = trees_.front();
        for (std::size_t i = 0; i < out.parts.size(); i++) {
            for (std::size_t child = tree[i * 2]; child != 0 && child < out.parts.size(); child = tree[child * 2 + 1]) {
                if (child <= i || out.parts[child].parent >= 0) {
                    throw Wrong("its parts' tree goes round in a circle");
                }
                out.parts[child].parent = static_cast<int>(i);
            }
        }
    }

    CreatureMotion read_motion(const Creature &creature, std::size_t at, std::size_t size, std::size_t index) {
        const Bytes data = in_.at(at, size);
        // (one of the disc's, c0164, has motions of a part more than its model, which the game never draws)
        const std::size_t parts = creature.parts.size(), vectors_at = get32(data, 4);
        if (data[0x0E] < parts || kMotionHead + std::size_t{data[0x0E]} * kLevel > size || vectors_at > size) {
            throw Wrong("motion " + std::to_string(index) + " is not of the model's parts");
        }
        const std::size_t vector_count = (size - vectors_at) / kVector;
        const auto vector = [&](std::uint16_t number) {
            if (number >= vector_count) {
                throw Wrong("motion " + std::to_string(index) + " names a value it does not have");
            }
            return get_vec3(data, vectors_at + std::size_t{number} * kVector);
        };
        CreatureMotion out;
        out.name = "Motion " + std::string(index < 10 ? "0" : "") + std::to_string(index);
        out.frame_count = get16(data, 0x0C);
        out.keys.resize(parts);
        out.part_flags.resize(parts);
        std::vector<std::uint8_t> tree(parts * 2);
        for (std::size_t p = 0; p < parts; p++) {
            const Bytes level = data.subspan(kMotionHead + p * kLevel, kLevel);
            out.part_flags[p] = level[2];
            tree[p * 2] = level[3];
            tree[p * 2 + 1] = level[4];
            const std::size_t keys_at = get32(level, 8), keys = level[0];
            if (keys_at == 0) {
                continue;
            }
            if (keys_at > size || keys * kKey > size - keys_at) {
                throw Wrong("motion " + std::to_string(index) + " has keys outside it");
            }
            for (std::size_t k = 0; k < keys; k++) {
                const Bytes key = data.subspan(keys_at + k * kKey, kKey);
                MotionKeyPose pose;
                pose.frame = get16(key, 0);
                pose.length = get16(key, 2);
                pose.pose.position = vector(get16(key, 4));
                pose.position_in = vector(get16(key, 6));
                pose.position_out = vector(get16(key, 8));
                pose.pose.rotation = vector(get16(key, 0x0A));
                pose.rotation_in = vector(get16(key, 0x0C));
                pose.rotation_out = vector(get16(key, 0x0E));
                pose.pose.scale = vector(get16(key, 0x10));
                out.keys[p].push_back(pose);
            }
        }
        trees_.push_back(std::move(tree));
        return out;
    }

    In in_;
    std::size_t model_ = 0, motions_ = 0, textures_ = 0;
    TextureMemory memory_;
    std::map<std::uint64_t, int> pictures_;
    std::vector<std::vector<std::uint8_t>> trees_; // each motion's: each part's first child and next sibling
};

// ---- Writing: the model ----------------------------------------------------------------------------------------------
// Where in the GS's memory a creature's pictures are, as the disc's: up to four of 256 colours each, from 0x3540 to the
// held weapon's at 0x3940 (0x400 blocks of 256 bytes), each with its colours from 0x3E80
constexpr std::uint32_t kPicturesAt = 0x3540, kPicturesEnd = 0x3940, kBlockBytes = 256, kColoursAt = 0x3E80, kColourBlocks = 4;
constexpr std::uint32_t kSide = 256, kLargestSide = 512;
constexpr std::size_t kSheets = 4;

struct Sheet {
    IndexedPicture picture;
    std::uint32_t width = kSide, height = kSide;
    bool clear = false;
};

struct Placed {
    std::size_t sheet = 0;
    std::array<float, 2> corner{}, size{1, 1}; // where in the sheet, as parts of it
    bool alone = true;                         // the sheet's only picture: its coordinates may repeat
};

std::uint32_t power_of_two(std::uint32_t side) {
    std::uint32_t out = 16;
    while (out < side && out < kLargestSide) {
        out *= 2;
    }
    return out;
}

std::uint32_t log2_of(std::uint32_t side) {
    std::uint32_t out = 0;
    while ((1U << out) < side) {
        out++;
    }
    return out;
}

// The picture's own colours when it has 256 at most, each kept as it is: a creature's clear pixels keep their colour,
// which the game draws (it blends by the texture's alpha only where the block says so); else with_256_colours's
IndexedPicture sheet_colours(const Picture &picture) {
    std::map<std::uint32_t, std::uint8_t> index;
    IndexedPicture out;
    out.pixels.reserve(picture.rgba.size() / 4);
    for (std::size_t i = 0; i + 4 <= picture.rgba.size(); i += 4) {
        std::uint32_t rgba = 0;
        std::memcpy(&rgba, &picture.rgba[i], 4);
        auto [at, fresh] = index.try_emplace(rgba, static_cast<std::uint8_t>(out.colours.size()));
        if (fresh) {
            if (out.colours.size() == 256) {
                return with_256_colours(picture);
            }
            out.colours.push_back({picture.rgba[i], picture.rgba[i + 1], picture.rgba[i + 2], picture.rgba[i + 3]});
        }
        out.pixels.push_back(at->second);
    }
    return out;
}

// The pictures put on at most four sheets, each a part of the sheet when there are more
std::pair<std::vector<Sheet>, std::vector<Placed>> make_sheets(const std::vector<Picture> &pictures) {
    std::vector<Sheet> sheets;
    std::vector<Placed> placed(pictures.size());
    const std::size_t count = std::min(pictures.size(), kSheets);
    std::vector<std::pair<std::uint32_t, std::uint32_t>> sizes, layouts;
    std::vector<std::vector<std::size_t>> groups;
    for (std::size_t s = 0; s < count; s++) {
        std::vector<std::size_t> on; // the pictures on this sheet
        for (std::size_t i = s; i < pictures.size(); i += count) {
            on.push_back(i);
        }
        std::uint32_t columns = 1, rows = 1;
        while (std::size_t{columns} * rows < on.size()) {
            (columns <= rows ? columns : rows) *= 2;
        }
        Sheet sheet;
        if (on.size() == 1) {
            constexpr std::uint32_t kNarrowest = 128; // (8 bits a pixel: the GS's buffer width is in twos of 64)
            sheet.width = std::max(kNarrowest, power_of_two(pictures[on[0]].width));
            sheet.height = power_of_two(pictures[on[0]].height);
        }
        sizes.emplace_back(sheet.width, sheet.height);
        groups.push_back(std::move(on));
        layouts.emplace_back(columns, rows);
    }
    // the largest halved until all are in the room
    const auto bytes = [&sizes] {
        std::size_t total = 0;
        for (const auto &[w, h] : sizes) {
            total += std::size_t{w} * h;
        }
        return total;
    };
    while (bytes() > std::size_t{kPicturesEnd - kPicturesAt} * kBlockBytes) {
        auto largest = std::max_element(sizes.begin(), sizes.end(), [](const auto &a, const auto &b) { return a.first * a.second < b.first * b.second; });
        (largest->first >= largest->second && largest->first > 128 ? largest->first : largest->second) /= 2;
    }
    for (std::size_t s = 0; s < groups.size(); s++) {
        const std::vector<std::size_t> &on = groups[s];
        const auto [columns, rows] = layouts[s];
        Sheet sheet;
        std::tie(sheet.width, sheet.height) = sizes[s];
        Picture all{sheet.width, sheet.height, std::vector<std::uint8_t>(std::size_t{sheet.width} * sheet.height * 4, 255)};
        const std::uint32_t width = sheet.width / columns, height = sheet.height / rows;
        for (std::size_t k = 0; k < on.size(); k++) {
            const Picture part = scaled_picture(pictures[on[k]], width, height);
            const std::size_t left = k % columns * width, top = k / columns * height;
            for (std::size_t y = 0; y < height; y++) {
                std::copy_n(part.rgba.begin() + static_cast<std::ptrdiff_t>(y * width * 4), width * 4,
                            all.rgba.begin() + static_cast<std::ptrdiff_t>(((top + y) * sheet.width + left) * 4));
            }
            placed[on[k]] = {s,
                             {static_cast<float>(left) / static_cast<float>(sheet.width), static_cast<float>(top) / static_cast<float>(sheet.height)},
                             {1.0F / static_cast<float>(columns), 1.0F / static_cast<float>(rows)},
                             on.size() == 1};
        }
        sheet.picture = sheet_colours(all);
        sheet.clear = std::any_of(sheet.picture.colours.begin(), sheet.picture.colours.end(), [](const Rgba &c) { return c[3] < 255; });
        sheets.push_back(std::move(sheet));
    }
    return {std::move(sheets), std::move(placed)};
}

// Where sheet `index` is: after those before it
std::uint32_t sheet_at(const std::vector<Sheet> &sheets, std::size_t index) {
    std::uint32_t at = kPicturesAt;
    for (std::size_t i = 0; i < index; i++) {
        at += sheets[i].width * sheets[i].height / kBlockBytes;
    }
    return at;
}

std::uint64_t tex0_of(const std::vector<Sheet> &sheets, std::size_t index) {
    const Sheet &sheet = sheets[index];
    const std::uint64_t at = sheet_at(sheets, index), colours_at = kColoursAt + kColourBlocks * index;
    return at | std::uint64_t{sheet.width / 64} << 14 | 0x13ULL << 20 | std::uint64_t{log2_of(sheet.width)} << 26 |
           std::uint64_t{log2_of(sheet.height)} << 30 | std::uint64_t{sheet.clear} << 34 | colours_at << 37 | 4ULL << 61;
}

// One upload's 0x70 bytes before its image: a GIF packet of five registers, then the image's tag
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
    put64(out, at + 0x60, 0x0800000000000000 | (last ? 0x8000 : 0) | image_bytes / 16);
}

// The sheets as a texture table of one chunk (decomp: TextureTableHeader): each sheet's pixels and its colours
Blob texture_table(const std::vector<Sheet> &sheets) {
    constexpr std::size_t kUploadHead = 0x70, kColourBytes = 0x400, kChunk = 0x20, kFirst = 0x40;
    std::size_t size = kFirst;
    for (const Sheet &sheet : sheets) {
        size += kUploadHead + sheet.picture.pixels.size() + kUploadHead + kColourBytes;
    }
    if (sheets.empty()) { // (a chunk with nothing to upload)
        size += kQword;
    }
    Blob out(size);
    put32(out, 0x00, static_cast<std::uint32_t>(size));
    put32(out, 0x04, 1);
    put32(out, 0x10, static_cast<std::uint32_t>(kChunk));
    const auto qwords = static_cast<std::uint32_t>((size - kChunk - kQword) / kQword);
    put32(out, kChunk, 0x70000000 | qwords);              // the DMA's: the rest, then no more
    put32(out, kChunk + 0x1C, 0x51000000 | (qwords - 1)); // the VIF's DIRECTHL
    std::size_t at = kFirst;
    for (std::size_t i = 0; i < sheets.size(); i++) {
        const Sheet &sheet = sheets[i];
        put_upload(out, at, sheet_at(sheets, i), sheet.width / 64, 0x13, sheet.width,
                   sheet.height, sheet.picture.pixels.size(), false);
        std::copy(sheet.picture.pixels.begin(), sheet.picture.pixels.end(), out.begin() + static_cast<std::ptrdiff_t>(at + kUploadHead));
        at += kUploadHead + sheet.picture.pixels.size();
        put_upload(out, at, kColoursAt + kColourBlocks * static_cast<std::uint32_t>(i), 1, 0, 16, 16, kColourBytes, i + 1 == sheets.size());
        for (std::size_t c = 0; c < sheet.picture.colours.size(); c++) {
            const Rgba &colour = sheet.picture.colours[c];
            put32(out, at + kUploadHead + std::size_t{palette_place(static_cast<std::uint32_t>(c))} * 4,
                  colour[0] | static_cast<std::uint32_t>(colour[1]) << 8 | static_cast<std::uint32_t>(colour[2]) << 16 |
                      gs_alpha(colour[3]) << 24);
        }
        at += kUploadHead + kColourBytes;
    }
    return out;
}

// A block of a part's vertices (decomp: ModelWideData), as the disc's: TEX0 and TEX1 of both contexts, then two GIF tags
// of the same vertices, blended triangle strips, textured when tex0 is not 0
void put_block(Blob &out, std::uint64_t tex0, int shine, const std::vector<std::pair<const BodyVertex *, bool>> &corners, bool first) {
    constexpr std::uint64_t kTwoRegisters = 0x1000000000008002;
    const std::size_t at = out.size(), size = kBlockHead + corners.size() * kVertex + kQword;
    const auto count = static_cast<std::uint32_t>(corners.size());
    out.resize(at + size);
    put32(out, at, 0x10000000 | static_cast<std::uint32_t>(size / kQword - 1));
    put32(out, at + 0x1C, 0x6C06C0A0);
    put64(out, at + 0x20, kTwoRegisters);
    put64(out, at + 0x28, 0xE);
    put64(out, at + 0x30, tex0);
    put64(out, at + 0x38, 0x06);
    put64(out, at + 0x40, 0x60);
    put64(out, at + 0x48, 0x14);
    if (shine >= 0 && shine < BodySurface::kShines) { // (with none, as the disc's: no second context's registers at all)
        put64(out, at + 0x50, kTwoRegisters);
        put64(out, at + 0x58, 0xE);
        put64(out, at + 0x60, kShines[static_cast<std::size_t>(shine)]);
        put64(out, at + 0x68, 0x07);
        put64(out, at + 0x70, 0x60);
        put64(out, at + 0x78, 0x15);
    }
    // PRIM in the tags' high words: a triangle strip, shaded, fogged, blended, and textured or not (TME)
    const std::uint32_t prim = tex0 != 0 ? 0x003E4000 : 0x00364000;
    put32(out, at + 0x8C, 0x6C00C000 | (count * 4 + 2) << 16);
    put32(out, at + 0x90, 0x8000 | count);
    put32(out, at + 0x94, 0x30000000 | prim);
    put64(out, at + 0x98, 0x412);
    put32(out, at + 0xA0, 0x8000 | count);
    put32(out, at + 0xA4, 0x31000000 | prim);
    put64(out, at + 0xA8, 0x412);
    for (std::size_t i = 0; i < corners.size(); i++) {
        const Vertex &vertex = corners[i].first->vertex;
        const std::size_t to = at + kBlockHead + i * kVertex;
        put_vec3(out, to, vertex.position);
        put_float(out, to + 0x0C, 1);
        put_vec3(out, to + 0x10, vertex.normal);
        put32(out, to + 0x1C, corners[i].second ? kNoTriangle : 0);
        put_float(out, to + 0x20, vertex.uv[0]);
        put_float(out, to + 0x24, vertex.uv[1]);
        put_float(out, to + 0x28, 1);
        put32(out, to + 0x2C, corners[i].first->on_parent ? 1 : 0);
        for (std::size_t c = 0; c < 4; c++) {
            put_float(out, to + 0x30 + c * 4, colour_to_gs(vertex.colour[c]));
        }
    }
    put32(out, at + size - 4, first ? 0x15000280 : 0x17000000);
}

// The three points in one place that the disc's last part ends with
void put_end_block(Blob &out) {
    const std::size_t at = out.size(), size = kBlockHead + 3 * kVertex + kQword;
    out.resize(at + size);
    put32(out, at, 0x10000000 | static_cast<std::uint32_t>(size / kQword - 1));
    put32(out, at + 0x1C, 0x6C06C0A0);
    put64(out, at + 0x20, 0x1000000000008002);
    put64(out, at + 0x28, 0xE);
    put64(out, at + 0x38, 0x06);
    put64(out, at + 0x48, 0x14);
    put32(out, at + 0x8C, 0x6C0EC000);
    put32(out, at + 0x90, 0x8003);
    put32(out, at + 0x94, 0x30324000);
    put64(out, at + 0x98, 0x412);
    put32(out, at + 0xA0, 0x8003);
    put32(out, at + 0xA4, 0x31324000);
    put64(out, at + 0xA8, 0x412);
    for (std::size_t i = 0; i < 3; i++) {
        const std::size_t to = at + kBlockHead + i * kVertex;
        put32(out, to + 0x1C, i < 2 ? kNoTriangle : 0);
        put_float(out, to + 0x28, 1);
    }
    put32(out, at + size - 4, 0x15000280);
}

// The surfaces' uv moved onto their sheets
std::vector<BodySurface> on_sheets(const Creature &creature, const std::vector<Placed> &placed) {
    std::vector<BodySurface> out = creature.surfaces;
    for (BodySurface &surface : out) {
        if (surface.picture < 0) {
            continue;
        }
        const Placed &where = placed[static_cast<std::size_t>(surface.picture)];
        if (where.alone) {
            continue;
        }
        for (BodyVertex &v : surface.vertices) {
            for (std::size_t i = 0; i < 2; i++) {
                const float edge = 0.5F / kSide / where.size[i];
                v.vertex.uv[i] = where.corner[i] + std::clamp(v.vertex.uv[i], edge, 1 - edge) * where.size[i];
            }
        }
    }
    return out;
}

Blob write_model(const Creature &creature, const std::vector<BodySurface> &surfaces, const std::vector<Sheet> &sheets,
                 const std::vector<Placed> &placed) {
    const std::size_t parts = creature.parts.size();
    Blob out(kParts + parts * kPart);
    put16(out, 4, static_cast<std::uint16_t>(parts));
    for (std::size_t i = 0; i < Creature::kPoints; i++) {
        const CreaturePoint &point = creature.points[i];
        put_vec3(out, kPoints + i * kPoint, point.offset);
        out[kPoints + i * kPoint + 12] = point.part >= 0 ? static_cast<std::uint8_t>(point.part) : kNoPart;
    }
    for (std::size_t p = 0; p < parts; p++) {
        const std::size_t row = kParts + p * kPart;
        put32(out, row, static_cast<std::uint32_t>(out.size()));
        out[row + 7] = creature.parts[p].seam >= 0 ? static_cast<std::uint8_t>(creature.parts[p].seam) : kNoPart;
        for (std::size_t slot = 0; slot < 3; slot++) {
            if (creature.slot_parts[slot] == p) {
                out[row + 6] = static_cast<std::uint8_t>(slot + 1);
            }
        }
        std::uint16_t blocks = 0;
        for (const BodySurface &surface : surfaces) {
            if (surface.part != static_cast<int>(p) || surface.triangles.empty()) {
                continue;
            }
            std::uint64_t tex0 = 0;
            if (surface.picture >= 0) {
                const std::size_t sheet = placed[static_cast<std::size_t>(surface.picture)].sheet;
                tex0 = tex0_of(sheets, sheet);
            }
            std::vector<std::pair<const BodyVertex *, bool>> corners; // the vertex, and that no triangle ends with it
            const auto finish = [&] {
                if (!corners.empty()) {
                    put_block(out, tex0, surface.shine, corners, blocks == 0);
                    corners.clear();
                    blocks++;
                }
            };
            for (const Strip &strip : make_strips(surface.triangles, kBlockVertices)) {
                if (corners.size() + strip.size() > kBlockVertices) {
                    finish();
                }
                for (std::size_t i = 0; i < strip.size(); i++) {
                    corners.emplace_back(&surface.vertices[strip[i]], i < 2);
                }
            }
            finish();
        }
        if (p + 1 == parts) {
            put_end_block(out);
            blocks++;
        }
        put16(out, row + 4, blocks);
    }
    put32(out, 0, static_cast<std::uint32_t>(out.size()));
    return out;
}

// ---- Writing: the motions --------------------------------------------------------------------------------------------
class Vectors {
public:
    std::uint16_t number(const Vec3 &v) {
        const auto [found, fresh] = numbers_.try_emplace(v, static_cast<std::uint16_t>(list_.size()));
        if (fresh) {
            if (list_.size() >= 0xFFFF) {
                throw Wrong("a motion with more than 65535 values");
            }
            list_.push_back(v);
        }
        return found->second;
    }
    const std::vector<Vec3> &list() const { return list_; }

private:
    std::map<Vec3, std::uint16_t> numbers_;
    std::vector<Vec3> list_;
};

// Each part's first child and next sibling, from the parents
std::vector<std::pair<std::uint8_t, std::uint8_t>> tree_of(const Creature &creature) {
    std::vector<std::pair<std::uint8_t, std::uint8_t>> out(creature.parts.size());
    std::vector<int> last_child(creature.parts.size(), -1);
    for (std::size_t i = 0; i < creature.parts.size(); i++) {
        const int parent = creature.parts[i].parent;
        if (parent < 0) {
            continue;
        }
        if (parent >= static_cast<int>(i)) {
            throw Wrong("a part comes before the part it hangs on");
        }
        const auto p = static_cast<std::size_t>(parent);
        if (last_child[p] < 0) {
            out[p].first = static_cast<std::uint8_t>(i);
        } else {
            out[static_cast<std::size_t>(last_child[p])].second = static_cast<std::uint8_t>(i);
        }
        last_child[p] = static_cast<int>(i);
    }
    return out;
}

Blob write_motion(const Creature &creature, const CreatureMotion &motion) {
    const std::size_t parts = creature.parts.size();
    if (motion.keys.size() != parts) {
        throw Wrong("motion \"" + motion.name + "\" is not of the model's parts");
    }
    const auto tree = tree_of(creature);
    Vectors vectors;
    vectors.number({0, 0, 0});
    std::size_t keys = 0;
    for (const auto &list : motion.keys) {
        keys += list.size();
    }
    Blob out(kMotionHead + parts * kLevel + keys * kKey);
    put16(out, 0x0C, motion.frame_count);
    out[0x0E] = static_cast<std::uint8_t>(parts);
    std::size_t at = kMotionHead + parts * kLevel;
    for (std::size_t p = 0; p < parts; p++) {
        const std::size_t level = kMotionHead + p * kLevel;
        const auto &list = motion.keys[p];
        if (list.size() > 0xFF) {
            throw Wrong("motion \"" + motion.name + "\" has more than 255 keys for a part");
        }
        out[level] = static_cast<std::uint8_t>(list.size());
        out[level + 1] = static_cast<std::uint8_t>(p);
        out[level + 2] = p < motion.part_flags.size() ? motion.part_flags[p] : static_cast<std::uint8_t>(p & 0x7F);
        out[level + 3] = tree[p].first;
        out[level + 4] = tree[p].second;
        put32(out, level + 8, list.empty() ? 0 : static_cast<std::uint32_t>(at));
        for (const MotionKeyPose &key : list) {
            put16(out, at, key.frame);
            put16(out, at + 2, key.length);
            put16(out, at + 4, vectors.number(key.pose.position));
            put16(out, at + 6, vectors.number(key.position_in));
            put16(out, at + 8, vectors.number(key.position_out));
            put16(out, at + 0x0A, vectors.number(key.pose.rotation));
            put16(out, at + 0x0C, vectors.number(key.rotation_in));
            put16(out, at + 0x0E, vectors.number(key.rotation_out));
            put16(out, at + 0x10, vectors.number(key.pose.scale));
            at += kKey;
        }
    }
    out.resize(aligned(out.size(), kQword));
    put32(out, 4, static_cast<std::uint32_t>(out.size()));
    for (const Vec3 &v : vectors.list()) {
        const std::size_t to = out.size();
        out.resize(to + kVector);
        put_vec3(out, to, v);
    }
    out.resize(aligned(out.size(), kQword));
    put32(out, 0, static_cast<std::uint32_t>(out.size()));
    return out;
}

Blob write_motions(const Creature &creature) {
    const std::size_t count = creature.motions.size();
    Blob out(kQword + count * kQword);
    put32(out, 4, static_cast<std::uint32_t>(count));
    for (std::size_t i = 0; i < count; i++) {
        if (i + 1 < count) { // (entry k + 1 is motion k's, and the last has none: the disc's are so)
            put32(out, kQword * (i + 2), static_cast<std::uint32_t>(i));
            put32(out, kQword * (i + 2) + 4, static_cast<std::uint32_t>(out.size()));
        }
        const Blob motion = write_motion(creature, creature.motions[i]);
        out.insert(out.end(), motion.begin(), motion.end());
    }
    put32(out, 0, static_cast<std::uint32_t>(out.size()));
    return out;
}

void check(const Creature &creature) {
    const std::size_t parts = creature.parts.size();
    if (parts == 0 || parts > Creature::kMostParts) {
        throw Wrong(std::to_string(parts) + " parts, and the game has room for 1 to " + std::to_string(Creature::kMostParts));
    }
    if (creature.motions.empty() || creature.motions.size() > Creature::kMostMotions) {
        throw Wrong(std::to_string(creature.motions.size()) + " motions, and the game has room for 1 to " +
                    std::to_string(Creature::kMostMotions));
    }
    for (const CreaturePart &part : creature.parts) {
        if (part.seam >= static_cast<int>(parts) || part.parent >= static_cast<int>(parts)) {
            throw Wrong("a part hangs on a part that is not there");
        }
    }
    for (const CreaturePoint &point : creature.points) {
        if (point.part >= static_cast<int>(parts)) {
            throw Wrong("a point is on a part that is not there");
        }
    }
    for (const BodySurface &surface : creature.surfaces) {
        if (surface.part < 0 || surface.part >= static_cast<int>(parts) ||
            surface.picture >= static_cast<int>(creature.pictures.size())) {
            throw Wrong("a surface of a part or a picture that is not there");
        }
        for (const std::uint32_t index : surface.triangles) {
            if (index >= surface.vertices.size()) {
                throw Wrong("a triangle with a corner that is not there");
            }
        }
    }
}

Blob write(const Creature &creature, std::span<const std::uint8_t> like, std::size_t room) {
    check(creature);
    const In from(like);
    const Bytes head = from.at(0, kHead);
    // what is kept of `like`: its posed model, and its sound bank's two parts
    const std::size_t posed_at = get32(head, kPosedAt), sound_head_at = get32(head, kSoundHeadAt), sound_data_at = get32(head, kSoundDataAt);
    const std::size_t sound_head_size = get32(head, kSoundHeadSize), sound_data_size = get32(head, kSoundDataSize);
    const Bytes posed = posed_at != 0 ? from.at(posed_at, get32(from.at(posed_at, 4), 0)) : Bytes{};
    const bool sound = sound_head_at != 0 && sound_data_at != 0;
    const Bytes sound_head = sound ? from.at(sound_head_at, sound_head_size) : Bytes{};
    const Bytes sound_data = sound ? from.at(sound_data_at, sound_data_size) : Bytes{};

    auto [sheets, placed] = make_sheets(creature.pictures);
    const Blob model = write_model(creature, on_sheets(creature, placed), sheets, placed);
    const Blob motions = write_motions(creature);
    const Blob textures = texture_table(sheets);

    Blob out(kHead);
    const auto put_part = [&out](std::size_t offset_at, Bytes part, std::size_t align) {
        out.resize(aligned(out.size(), align));
        put32(out, offset_at, static_cast<std::uint32_t>(out.size()));
        out.insert(out.end(), part.begin(), part.end());
    };
    put_part(kModelAt, model, kQword);
    put_part(kMotionsAt, motions, kQword);
    put_part(kTexturesAt, textures, kQword);
    if (!posed.empty()) {
        put_part(kPosedAt, posed, kQword);
    }
    const std::size_t kept = out.size();
    if (kept > room) {
        throw Wrong("it is " + std::to_string(kept / 1024) + " KB, and the game has room for " + std::to_string(room / 1024) +
                    " KB: fewer triangles, smaller pictures or fewer keys");
    }
    if (sound) {
        constexpr std::size_t kSoundAlign = 0x40;
        put_part(kSoundHeadAt, sound_head, kSoundAlign);
        put_part(kSoundDataAt, sound_data, kSoundAlign);
        put32(out, kSoundHeadSize, static_cast<std::uint32_t>(sound_head_size));
        put32(out, kSoundDataSize, static_cast<std::uint32_t>(sound_data_size));
    }
    out.resize(aligned(out.size(), kQword));
    constexpr std::size_t kLoadBuffer = 0x100000; // (decomp: file_load_buffer, which the whole file is read into)
    if (out.size() > kLoadBuffer) {
        throw Wrong("it is " + std::to_string(out.size() / 1024) + " KB with its sounds, and the game reads at most " +
                    std::to_string(kLoadBuffer / 1024) + " KB");
    }
    return out;
}

} // namespace

std::vector<Pose> Creature::poses(std::size_t motion, float frame) const {
    std::vector<Pose> out(parts.size());
    if (motion >= motions.size()) {
        return out;
    }
    const CreatureMotion &m = motions[motion];
    for (std::size_t p = 0; p < parts.size() && p < m.keys.size(); p++) {
        const auto &keys = m.keys[p];
        if (keys.empty()) { // (the game leaves it as it was: here, as the first motion starts)
            if (motion != 0 && !motions[0].keys[p].empty()) {
                out[p] = motions[0].keys[p].front().pose;
            }
            continue;
        }
        // as Motion_StepModel: the key the frame is in, and the next; past the last, the first
        std::size_t next = 0;
        while (next < keys.size() && frame >= keys[next].frame) {
            next++;
        }
        if (next == 0 || next == keys.size()) {
            out[p] = keys.front().pose;
            continue;
        }
        const MotionKeyPose &a = keys[next - 1], &b = keys[next];
        const float ratio = a.length != 0 ? (frame - a.frame) / a.length : 0;
        out[p].rotation = hermite(a.pose.rotation, b.pose.rotation, a.rotation_out, b.rotation_in, ratio);
        out[p].position = hermite(a.pose.position, b.pose.position, a.position_out, b.position_in, ratio);
        for (std::size_t i = 0; i < 3; i++) {
            out[p].scale[i] = a.pose.scale[i] * (1.0F - ratio) + b.pose.scale[i] * ratio;
        }
    }
    return out;
}

std::vector<Matrix> Creature::places(const std::vector<Pose> &poses) const {
    std::vector<Matrix> out(parts.size());
    for (std::size_t p = 0; p < parts.size(); p++) {
        const Matrix own = p < poses.size() ? poses[p].matrix() : Matrix{};
        const int parent = parts[p].parent;
        out[p] = parent >= 0 && parent < static_cast<int>(p) ? out[static_cast<std::size_t>(parent)] * own : own;
    }
    return out;
}

std::optional<Creature> read_creature(std::span<const std::uint8_t> chr, std::string *error) {
    try {
        return Reader(chr).read();
    } catch (const Wrong &wrong) {
        if (error != nullptr) {
            *error = wrong.what();
        }
        return std::nullopt;
    }
}

std::optional<std::vector<std::uint8_t>> write_creature(const Creature &creature, std::span<const std::uint8_t> like,
                                                        std::size_t room, std::string *error) {
    try {
        return write(creature, like, room);
    } catch (const Wrong &wrong) {
        if (error != nullptr) {
            *error = wrong.what();
        }
        return std::nullopt;
    }
}

} // namespace port::map
