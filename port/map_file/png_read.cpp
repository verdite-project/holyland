#include "png_read.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

// libchdr's miniz, declared as it is built (cmake/libchdr.cmake)
#define MINIZ_NO_STDIO
#define MINIZ_NO_ARCHIVE_APIS
#include "deps/miniz-3.1.2/miniz.h"

namespace port::map {
namespace {

using Bytes = std::span<const std::uint8_t>;

constexpr std::array<std::uint8_t, 8> kSignature = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
constexpr std::uint32_t kMostSide = 4096;

std::uint32_t big32(Bytes b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at]) << 24 | static_cast<std::uint32_t>(b[at + 1]) << 16 |
           static_cast<std::uint32_t>(b[at + 2]) << 8 | b[at + 3];
}

enum ColourType : std::uint8_t { kGrey = 0, kRgb = 2, kPalette = 3, kGreyAlpha = 4, kRgba = 6 };

struct Header {
    std::uint32_t width = 0, height = 0;
    std::uint8_t depth = 0, type = 0, interlace = 0;

    unsigned channels() const {
        switch (type) {
        case kRgb: return 3;
        case kGreyAlpha: return 2;
        case kRgba: return 4;
        default: return 1;
        }
    }
    bool known() const {
        const bool small = depth == 1 || depth == 2 || depth == 4;
        switch (type) {
        case kGrey: return small || depth == 8 || depth == 16;
        case kPalette: return small || depth == 8;
        case kRgb:
        case kGreyAlpha:
        case kRgba: return depth == 8 || depth == 16;
        default: return false;
        }
    }
    std::size_t row_bytes() const { return (std::size_t{width} * channels() * depth + 7) / 8; }
    std::size_t pixel_bytes() const { return std::max<std::size_t>(1, channels() * depth / 8); }
};

std::uint8_t paeth(int left, int up, int corner) {
    const int guess = left + up - corner;
    const int to_left = std::abs(guess - left), to_up = std::abs(guess - up), to_corner = std::abs(guess - corner);
    if (to_left <= to_up && to_left <= to_corner) {
        return static_cast<std::uint8_t>(left);
    }
    return static_cast<std::uint8_t>(to_up <= to_corner ? up : corner);
}

// Each row starts with which filter it was written with; undone in place
bool unfilter(std::vector<std::uint8_t> &rows, const Header &header) {
    const std::size_t size = header.row_bytes(), back = header.pixel_bytes();
    const std::vector<std::uint8_t> nothing(size);
    for (std::uint32_t y = 0; y < header.height; y++) {
        std::uint8_t *row = &rows[y * (size + 1) + 1];
        const std::uint8_t *above = y > 0 ? row - size - 1 : nothing.data();
        const std::uint8_t filter = row[-1];
        if (filter > 4) {
            return false;
        }
        for (std::size_t i = 0; i < size; i++) {
            const int left = i >= back ? row[i - back] : 0, up = above[i], corner = i >= back ? above[i - back] : 0;
            const std::array<int, 5> add = {0, left, up, (left + up) / 2, paeth(left, up, corner)};
            row[i] = static_cast<std::uint8_t>(row[i] + add[filter]);
        }
    }
    return true;
}

// A channel's value as 8 bits; a palette's number as it is
std::uint8_t sample(const std::uint8_t *row, std::size_t index, const Header &header) {
    if (header.depth == 8) {
        return row[index];
    }
    if (header.depth == 16) {
        return row[index * 2];
    }
    const unsigned bit = static_cast<unsigned>(index * header.depth % 8), most = (1U << header.depth) - 1;
    const unsigned value = row[index * header.depth / 8] >> (8 - header.depth - bit) & most;
    return static_cast<std::uint8_t>(header.type == kPalette ? value : value * 255 / most);
}

} // namespace

std::optional<Picture> read_png(Bytes file, std::string *error) {
    const auto fail = [error](const char *what) {
        if (error != nullptr) {
            *error = what;
        }
        return std::nullopt;
    };
    if (file.size() < kSignature.size() || !std::equal(kSignature.begin(), kSignature.end(), file.begin())) {
        return fail("not a PNG");
    }
    Header header;
    std::vector<std::uint8_t> packed;
    std::vector<std::array<std::uint8_t, 4>> palette;
    for (std::size_t at = kSignature.size(); file.size() - at >= 12;) {
        const std::size_t size = big32(file, at);
        if (size > file.size() - at - 12) {
            return fail("a damaged PNG");
        }
        const std::string_view name(reinterpret_cast<const char *>(&file[at + 4]), 4);
        const Bytes data = file.subspan(at + 8, size);
        if (name == "IHDR" && size >= 13) {
            header = {big32(data, 0), big32(data, 4), data[8], data[9], data[12]};
        } else if (name == "PLTE") {
            for (std::size_t i = 0; i + 2 < size; i += 3) {
                palette.push_back({data[i], data[i + 1], data[i + 2], 255});
            }
        } else if (name == "tRNS" && header.type == kPalette) {
            for (std::size_t i = 0; i < std::min(size, palette.size()); i++) {
                palette[i][3] = data[i];
            }
        } else if (name == "IDAT") {
            packed.insert(packed.end(), data.begin(), data.end());
        }
        at += size + 12;
    }
    if (header.width == 0 || header.height == 0 || header.width > kMostSide || header.height > kMostSide || !header.known()) {
        return fail("a PNG of a size or kind that is not read");
    }
    if (header.interlace != 0) {
        return fail("an interlaced PNG, which is not read");
    }
    std::vector<std::uint8_t> rows((header.row_bytes() + 1) * header.height);
    mz_ulong size = static_cast<mz_ulong>(rows.size());
    if (mz_uncompress(rows.data(), &size, packed.data(), static_cast<mz_ulong>(packed.size())) != MZ_OK ||
        size != rows.size() || !unfilter(rows, header)) {
        return fail("a damaged PNG");
    }
    Picture out{header.width, header.height, {}};
    out.rgba.reserve(std::size_t{out.width} * out.height * 4);
    const unsigned channels = header.channels();
    for (std::uint32_t y = 0; y < header.height; y++) {
        const std::uint8_t *row = &rows[y * (header.row_bytes() + 1) + 1];
        for (std::size_t x = 0; x < header.width; x++) {
            const auto channel = [&](unsigned c) { return sample(row, x * channels + c, header); };
            std::array<std::uint8_t, 4> pixel{};
            if (header.type == kPalette) {
                if (channel(0) >= palette.size()) {
                    return fail("a damaged PNG");
                }
                pixel = palette[channel(0)];
            } else if (channels >= 3) {
                pixel = {channel(0), channel(1), channel(2), channels == 4 ? channel(3) : std::uint8_t{255}};
            } else {
                pixel = {channel(0), channel(0), channel(0), channels == 2 ? channel(1) : std::uint8_t{255}};
            }
            out.rgba.insert(out.rgba.end(), pixel.begin(), pixel.end());
        }
    }
    return out;
}

} // namespace port::map
