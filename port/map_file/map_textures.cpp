#include "map_textures.hpp"

#include <algorithm>
#include <array>

#include "gsn_vram.h"
#include "little_endian.hpp"

namespace port::map {
namespace {

constexpr std::size_t kQword = 16;
// the GS's registers for an upload
constexpr std::uint64_t kBitBltBuf = 0x50, kTrxPos = 0x51, kTrxReg = 0x52;
constexpr unsigned kGifPacked = 0, kGifImage = 2;

// TEX0's fields
struct Tex0 {
    std::uint32_t base, width64, format, log2_width, log2_height, has_alpha, clut_base, clut_format, clut_linear, clut_offset;
};

Tex0 tex0_of(std::uint64_t word) {
    const auto bits = [word](int shift, int width) {
        return static_cast<std::uint32_t>(word >> shift & ((std::uint64_t{1} << width) - 1));
    };
    return {bits(0, 14), bits(14, 6), bits(20, 6), bits(26, 4), bits(30, 4), bits(34, 1),
            bits(37, 14), bits(51, 4), bits(55, 1), bits(56, 5)};
}

using Colour = std::array<std::uint8_t, 4>;

std::uint8_t opaque_255(std::uint32_t gs_alpha) { return static_cast<std::uint8_t>(std::min(gs_alpha * 2, 255U)); }

Colour colour_of(std::uint32_t pixel, std::uint32_t format) {
    if (format == GSN_PSMCT16 || format == GSN_PSMCT16S) {
        const auto wide = [pixel](int shift) { return static_cast<std::uint8_t>((pixel >> shift & 31) << 3); };
        return {wide(0), wide(5), wide(10), static_cast<std::uint8_t>(pixel & 0x8000 ? 255 : 0)};
    }
    const std::uint8_t alpha = format == GSN_PSMCT24 ? 255 : opaque_255(pixel >> 24);
    return {static_cast<std::uint8_t>(pixel), static_cast<std::uint8_t>(pixel >> 8),
            static_cast<std::uint8_t>(pixel >> 16), alpha};
}

std::vector<Colour> colour_table(const std::uint8_t *vram, const Tex0 &tex0, std::size_t count) {
    std::vector<Colour> colours(count);
    for (std::size_t i = 0; i < count; i++) {
        const auto entry = static_cast<std::uint32_t>(i + tex0.clut_offset * 16);
        // the GS's usual arrangement (CSM1): 16 a row, the second and third eight of every 32 exchanged
        const std::uint32_t place = (entry & ~0x18U) | (entry & 8U) << 1 | (entry & 16U) >> 1;
        const std::uint32_t x = count == 16 ? static_cast<std::uint32_t>(i) & 7U : place & 15U;
        const std::uint32_t y = count == 16 ? static_cast<std::uint32_t>(i) >> 3 : place >> 4;
        const std::uint32_t pixel = tex0.clut_linear
                                        ? gsn_vram_read(vram, tex0.clut_format, tex0.clut_base, 1, entry, 0)
                                        : gsn_vram_read(vram, tex0.clut_format, tex0.clut_base, 1, x, y);
        colours[i] = colour_of(pixel, tex0.clut_format);
    }
    return colours;
}

} // namespace

TextureMemory::TextureMemory() : vram_(GSN_VRAM_BYTES) {}

void TextureMemory::upload_map_packet(const MapFile &map, int index) {
    std::size_t at = map.part_offset(MapFile::Part::textures);
    for (int i = 0; i <= index; i++) {
        const auto head = map.bytes_at(at, kQword);
        if (!head) {
            return;
        }
        const std::size_t size = std::size_t{get16(*head, 0)} * kQword;
        const auto packet = map.bytes_at(at + kQword, size);
        if (i == index && packet) {
            upload_gif(*packet);
        }
        at += kQword + size;
    }
}

void TextureMemory::upload_table(const MapFile &map, std::size_t offset) {
    const auto head = map.bytes_at(offset, kQword);
    const std::size_t count = head ? get32(*head, 4) : 0;
    for (std::size_t i = 0; i < count; i++) {
        const auto entry = map.bytes_at(offset + kQword * (i + 1), kQword);
        if (!entry) {
            return;
        }
        const std::size_t at = offset + get32(*entry, 0);
        const auto chunk = map.bytes_at(at, kQword);
        const auto packet = chunk ? map.bytes_at(at + kQword, std::size_t{get16(*chunk, 0)} * kQword) : std::nullopt;
        if (packet) {
            upload_gif(*packet);
        }
    }
}

// A VIF DIRECT's quadword, then GIF packets: register writes that set an upload, and its pixels
void TextureMemory::upload_gif(std::span<const std::uint8_t> gif) {
    std::uint64_t bitbltbuf = 0, trxpos = 0, trxreg = 0;
    std::size_t at = kQword;

    while (at + kQword <= gif.size()) {
        const std::uint64_t tag = get64(gif, at);
        const std::size_t loops = tag & 0x7FFF;
        const unsigned kind = static_cast<unsigned>(tag >> 58 & 3);
        const std::size_t registers = (tag >> 60) != 0 ? static_cast<std::size_t>(tag >> 60) : 16;
        const std::size_t size = loops * (kind == kGifPacked ? registers : 1) * kQword;
        at += kQword;
        const std::span<const std::uint8_t> data = gif.subspan(at, std::min(size, gif.size() - at));
        if (kind == kGifPacked) {
            for (std::size_t i = 0; i + kQword <= data.size(); i += kQword) {
                const std::uint64_t value = get64(data, i), to = get64(data, i + 8);
                if (to == kBitBltBuf) {
                    bitbltbuf = value;
                } else if (to == kTrxPos) {
                    trxpos = value;
                } else if (to == kTrxReg) {
                    trxreg = value;
                }
            }
        } else if (kind == kGifImage && gsn_psm_valid(static_cast<std::uint32_t>(bitbltbuf >> 56 & 63))) {
            GsnUpload upload;
            gsn_upload_begin(&upload, bitbltbuf, trxpos, trxreg);
            gsn_upload_data(&upload, vram_.data(), data.data(), data.size(), nullptr, nullptr);
        }
        at += size;
    }
}

Picture TextureMemory::picture(std::uint64_t word) const {
    const Tex0 tex0 = tex0_of(word);
    Picture out;
    if (!gsn_psm_valid(tex0.format) || tex0.log2_width > 10 || tex0.log2_height > 10) {
        return out;
    }
    const int bits = gsn_psm_bits(tex0.format);
    std::vector<Colour> colours;
    if (bits <= 8) {
        if (!gsn_psm_valid(tex0.clut_format)) {
            return out;
        }
        colours = colour_table(vram_.data(), tex0, bits == 4 ? 16 : 256);
    }
    out.width = 1U << tex0.log2_width;
    out.height = 1U << tex0.log2_height;
    out.rgba.reserve(std::size_t{out.width} * out.height * 4);
    std::vector<std::uint32_t> row(out.width);
    for (std::uint32_t y = 0; y < out.height; y++) {
        gsn_vram_read_row(vram_.data(), tex0.format, tex0.base, tex0.width64, 0, y, out.width, row.data());
        for (const std::uint32_t pixel : row) {
            Colour colour = bits <= 8 ? colours[pixel] : colour_of(pixel, tex0.format);
            if (!tex0.has_alpha) {
                colour[3] = 255;
            }
            out.rgba.insert(out.rgba.end(), colour.begin(), colour.end());
        }
    }
    return out;
}

} // namespace port::map
