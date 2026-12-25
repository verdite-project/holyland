#include "texture_pack.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <map>

#include "gsn_vram.h"
#include "little_endian.hpp"

namespace port::map {
namespace {

// ---- Where the disc's maps keep them, in the GS's blocks of 256 bytes (and pages of 32 blocks) ---------------------
constexpr std::uint32_t kPage = 32;
constexpr std::uint32_t kRoomsAt = 0x2E40, kLateAt = 0x3840, kRoomsEnd = 0x3C40, kColoursAt = 0x3D40;
constexpr std::uint32_t kColourTable = 4; // 256 colours of 4 bytes
constexpr std::uint32_t kLeastSide = 16, kMostSide = 512;

// A map's packets that upload textures: 32-bit pixels, `width` a row
struct PacketPlace {
    std::size_t index;
    std::uint32_t at, end, width;
};
constexpr PacketPlace kFirst = {0, kRoomsAt, 0x3540, 128}, kSecond = {1, 0x3540, kRoomsEnd, 128},
                      kSecondShort = {1, 0x3540, kLateAt, 128}, kLate = {2, kLateAt, kRoomsEnd, 128},
                      kColours = {5, kColoursAt, 0x3E80, 64};

// ---- Pictures' sizes -----------------------------------------------------------------------------------------------
std::uint32_t power_of_two(std::uint32_t side) { return std::bit_ceil(std::clamp(side, kLeastSide, kMostSide)); }

struct Sized {
    std::uint32_t width, height;
    TextureUse use;

    // A page is 128 x 64 pixels; one half of it 64 x 64, in a row of its blocks
    std::uint32_t blocks() const {
        if (width <= 64 && height <= 64) {
            return kPage / 2;
        }
        return (width + 127) / 128 * ((height + 63) / 64) * kPage;
    }
    std::uint32_t width64() const { return std::max(2U, width / 64); }
};

std::uint32_t blocks_of(const std::vector<Sized> &sizes, TextureUse use) {
    std::uint32_t whole = 0, half = 0;
    for (const Sized &size : sizes) {
        if (size.use == use) {
            (size.blocks() < kPage ? half : whole) += size.blocks();
        }
    }
    return whole + (half + kPage - 1) / kPage * kPage;
}

// Halves the largest until all of a use fit in `room` blocks; how often
int make_fit(std::vector<Sized> &sizes, TextureUse use, std::uint32_t room) {
    int halvings = 0;
    while (blocks_of(sizes, use) > room) {
        Sized *largest = nullptr;
        for (Sized &size : sizes) {
            if (size.use == use && (largest == nullptr || size.width * size.height > largest->width * largest->height)) {
                largest = &size;
            }
        }
        if (largest == nullptr) {
            break;
        }
        (largest->width >= largest->height ? largest->width : largest->height) /= 2;
        halvings++;
    }
    return halvings;
}

// ---- 256 colours ---------------------------------------------------------------------------------------------------
using Colour = Rgba;

struct Counted {
    Colour colour;
    std::uint32_t pixels;
};

struct Box {
    std::span<Counted> colours;
    std::size_t widest = 0; // the channel its colours differ most in
    double spread = 0;      // how much, times how many pixels

    explicit Box(std::span<Counted> all) : colours(all) {
        double most = -1, pixels = 0;
        std::array<double, 4> sum{}, squares{};
        for (const Counted &one : colours) {
            pixels += one.pixels;
            for (std::size_t c = 0; c < 4; c++) {
                sum[c] += static_cast<double>(one.colour[c]) * one.pixels;
                squares[c] += static_cast<double>(one.colour[c]) * one.colour[c] * one.pixels;
            }
        }
        for (std::size_t c = 0; c < 4; c++) {
            const double variance = squares[c] - sum[c] * sum[c] / pixels;
            if (variance > most) {
                most = variance;
                widest = c;
            }
        }
        spread = colours.size() > 1 ? most : 0;
    }

    Colour mean() const {
        std::array<std::uint64_t, 4> sum{};
        std::uint64_t pixels = 0;
        for (const Counted &one : colours) {
            pixels += one.pixels;
            for (std::size_t c = 0; c < 4; c++) {
                sum[c] += std::uint64_t{one.colour[c]} * one.pixels;
            }
        }
        Colour out{};
        for (std::size_t c = 0; c < 4; c++) {
            out[c] = static_cast<std::uint8_t>((sum[c] + pixels / 2) / pixels);
        }
        return out;
    }

    std::pair<Box, Box> halves() const {
        const std::size_t c = widest;
        std::sort(colours.begin(), colours.end(), [c](const Counted &a, const Counted &b) { return a.colour[c] < b.colour[c]; });
        const std::uint8_t middle = mean()[c];
        const auto at = std::find_if(colours.begin(), colours.end(), [&](const Counted &one) { return one.colour[c] > middle; });
        const auto size = std::clamp<std::size_t>(static_cast<std::size_t>(at - colours.begin()), 1, colours.size() - 1);
        return {Box(colours.first(size)), Box(colours.subspan(size))};
    }
};

Colour colour_at(const Picture &picture, std::size_t pixel) {
    Colour out{};
    std::copy_n(&picture.rgba[pixel * 4], 4, out.begin());
    if (out[3] == 0) {
        out = {}; // (clear is clear, whatever its colour)
    }
    return out;
}

// ---- The GS's memory -----------------------------------------------------------------------------------------------
void write_colours(std::vector<std::uint8_t> &vram, std::uint32_t at, const std::vector<Colour> &colours) {
    for (std::size_t i = 0; i < colours.size(); i++) {
        const auto entry = static_cast<std::uint32_t>(i);
        const std::uint32_t place = palette_place(entry);
        const Colour &c = colours[i];
        gsn_vram_write(vram.data(), GSN_PSMCT32, at, 1, place & 15U, place >> 4,
                       c[0] | static_cast<std::uint32_t>(c[1]) << 8 | static_cast<std::uint32_t>(c[2]) << 16 | gs_alpha(c[3]) << 24);
    }
}

void write_pixels(std::vector<std::uint8_t> &vram, std::uint32_t at, const Sized &size, const std::vector<std::uint8_t> &pixels) {
    std::vector<std::uint32_t> row(size.width);
    for (std::uint32_t y = 0; y < size.height; y++) {
        std::copy_n(pixels.begin() + static_cast<std::ptrdiff_t>(std::size_t{y} * size.width), size.width, row.begin());
        gsn_vram_write_row(vram.data(), GSN_PSMT8, at, size.width64(), 0, y, size.width, row.data());
    }
}

std::uint64_t tex0_word(std::uint32_t at, const Sized &size, bool clear, std::uint32_t colours_at) {
    constexpr std::uint64_t kLoadWhenChanged = 4;
    return std::uint64_t{at} | std::uint64_t{size.width64()} << 14 | std::uint64_t{GSN_PSMT8} << 20 |
           static_cast<std::uint64_t>(std::countr_zero(size.width)) << 26 |
           static_cast<std::uint64_t>(std::countr_zero(size.height)) << 30 | std::uint64_t{clear} << 34 |
           std::uint64_t{colours_at} << 37 | kLoadWhenChanged << 61;
}

// A packet that uploads one place's memory: a VIF DIRECT, the transfer's registers, then the pixels. The file says its
// size before it; the packet starts with the quadword the DIRECT ends.
Blob upload_packet(const std::vector<std::uint8_t> &vram, const PacketPlace &place) {
    constexpr std::uint32_t kDirect = 0x51000000, kUpload = 0; // (DIRECTHL)
    constexpr std::size_t kHead = 0x70, kRow = 16;
    const std::uint32_t pixels = (place.end - place.at) * 64, height = pixels / place.width;
    const std::uint32_t image = pixels * 4 / 16;
    Blob out(kHead + std::size_t{image} * 16);
    put32(out, 12, kDirect | (6 + image));
    put64(out, 1 * kRow, 0x1000000000000004);
    put64(out, 1 * kRow + 8, 0xE);
    const std::array<std::array<std::uint64_t, 2>, 4> registers = {{
        {std::uint64_t{place.at} << 32 | std::uint64_t{place.width / 64} << 48, 0x50}, // where to, 32-bit pixels
        {0, 0x51},
        {place.width | std::uint64_t{height} << 32, 0x52},
        {kUpload, 0x53},
    }};
    for (std::size_t i = 0; i < registers.size(); i++) {
        put64(out, (2 + i) * kRow, registers[i][0]);
        put64(out, (2 + i) * kRow + 8, registers[i][1]);
    }
    put64(out, 6 * kRow, 0x0800000000008000 | image);
    std::vector<std::uint32_t> row(place.width);
    for (std::uint32_t y = 0; y < height; y++) {
        gsn_vram_read_row(vram.data(), GSN_PSMCT32, place.at, place.width / 64, 0, y, place.width, row.data());
        for (std::uint32_t x = 0; x < place.width; x++) {
            put32(out, kHead + (std::size_t{y} * place.width + x) * 4, row[x]);
        }
    }
    return out;
}

} // namespace

// The picture at another size: each new pixel is the mean of those it covers, by how solid they are
Picture scaled_picture(const Picture &from, std::uint32_t width, std::uint32_t height) {
    if (from.width == width && from.height == height) {
        return from;
    }
    Picture out{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
    const auto range = [](std::uint32_t i, std::uint32_t count, std::uint32_t source) {
        const auto low = static_cast<std::uint32_t>(std::uint64_t{i} * source / count);
        const auto high = static_cast<std::uint32_t>((std::uint64_t{i} + 1) * source / count);
        return std::pair{low, std::max(high, low + 1)};
    };
    for (std::uint32_t y = 0; y < height; y++) {
        const auto [top, bottom] = range(y, height, from.height);
        for (std::uint32_t x = 0; x < width; x++) {
            const auto [left, right] = range(x, width, from.width);
            std::array<std::uint64_t, 4> sum{};
            std::uint64_t pixels = 0;
            for (std::uint32_t v = top; v < bottom; v++) {
                for (std::uint32_t u = left; u < right; u++) {
                    const std::uint8_t *pixel = &from.rgba[(std::size_t{v} * from.width + u) * 4];
                    const std::uint64_t weight = std::uint64_t{pixel[3]} + 1; // (clear pixels' colours count a little)
                    for (std::size_t c = 0; c < 3; c++) {
                        sum[c] += pixel[c] * weight;
                    }
                    sum[3] += pixel[3];
                    pixels++;
                }
            }
            std::uint8_t *to = &out.rgba[(std::size_t{y} * width + x) * 4];
            for (std::size_t c = 0; c < 3; c++) {
                to[c] = static_cast<std::uint8_t>(sum[c] / (sum[3] + pixels));
            }
            to[3] = static_cast<std::uint8_t>(sum[3] / pixels);
        }
    }
    return out;
}

IndexedPicture with_256_colours(const Picture &picture) {
    const std::size_t pixels = std::size_t{picture.width} * picture.height;
    std::map<Colour, std::uint32_t> counts;
    for (std::size_t i = 0; i < pixels; i++) {
        counts[colour_at(picture, i)]++;
    }
    std::vector<Counted> all;
    for (const auto &[colour, count] : counts) {
        all.push_back({colour, count});
    }
    std::vector<Box> boxes = {Box(all)};
    while (boxes.size() < 256) {
        const auto worst = std::max_element(boxes.begin(), boxes.end(), [](const Box &a, const Box &b) { return a.spread < b.spread; });
        if (worst->spread <= 0) {
            break;
        }
        auto [low, high] = worst->halves();
        *worst = low;
        boxes.push_back(high);
    }
    IndexedPicture out;
    for (std::size_t i = 0; i < boxes.size(); i++) {
        out.colours.push_back(boxes[i].mean());
        for (const Counted &one : boxes[i].colours) {
            counts[one.colour] = static_cast<std::uint32_t>(i);
        }
    }
    out.pixels.reserve(pixels);
    for (std::size_t i = 0; i < pixels; i++) {
        out.pixels.push_back(static_cast<std::uint8_t>(counts[colour_at(picture, i)]));
    }
    return out;
}

std::uint32_t gs_alpha(std::uint8_t alpha) { return (alpha + 1U) / 2; }

std::uint32_t palette_place(std::uint32_t entry) { // (as map_textures.cpp)
    return (entry & ~0x18U) | (entry & 8U) << 1 | (entry & 16U) >> 1;
}

std::optional<TexturePack> pack_textures(std::span<const PackRequest> requests, std::string *error) {
    if (requests.size() > kTexturePictures) {
        if (error != nullptr) {
            *error = std::to_string(requests.size()) + " textures: a map has room for " + std::to_string(kTexturePictures);
        }
        return std::nullopt;
    }
    std::vector<Sized> sizes;
    bool any_late = false;
    for (const PackRequest &request : requests) {
        sizes.push_back({power_of_two(request.picture->width), power_of_two(request.picture->height), request.use});
        any_late = any_late || request.use == TextureUse::late_rooms;
    }
    TexturePack pack;
    pack.halvings = make_fit(sizes, TextureUse::rooms, (any_late ? kLateAt : kRoomsEnd) - kRoomsAt) +
                    make_fit(sizes, TextureUse::late_rooms, kRoomsEnd - kLateAt);

    std::vector<std::size_t> order(requests.size()); // whole pages first, so that they begin where a page does
    for (std::size_t i = 0; i < order.size(); i++) {
        order[i] = i;
    }
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return sizes[a].blocks() > sizes[b].blocks(); });

    std::vector<std::uint8_t> vram(GSN_VRAM_BYTES);
    std::uint32_t rooms_at = kRoomsAt, late_at = kLateAt;
    pack.tex0.resize(requests.size());
    for (const std::size_t i : order) {
        const IndexedPicture picture = with_256_colours(scaled_picture(*requests[i].picture, sizes[i].width, sizes[i].height));
        std::uint32_t &at = sizes[i].use == TextureUse::rooms ? rooms_at : late_at;
        const std::uint32_t colours_at = kColoursAt + static_cast<std::uint32_t>(i) * kColourTable;
        const bool clear = std::any_of(picture.colours.begin(), picture.colours.end(), [](const Colour &c) { return c[3] < 255; });
        write_pixels(vram, at, sizes[i], picture.pixels);
        write_colours(vram, colours_at, picture.colours);
        pack.tex0[i] = tex0_word(at, sizes[i], clear, colours_at);
        at += sizes[i].blocks();
    }
    for (const PacketPlace &place : {kFirst, any_late ? kSecondShort : kSecond, kColours}) {
        pack.packets[place.index] = upload_packet(vram, place);
    }
    if (any_late) {
        pack.packets[kLate.index] = upload_packet(vram, kLate);
    }
    return pack;
}

} // namespace port::map
