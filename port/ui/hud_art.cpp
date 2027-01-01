// The game's HUD frame (port/ui/hud_art.hpp)
#include "hud_art.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <span>
#include <utility>

extern "C" {
#include "port/platform.h"
}

namespace ui {
namespace {

// gage.tx2: how many textures at 4, and from 16 on 16 bytes for each, its offset first. At each offset a DMA tag and VIF
// codes (32 bytes), then the GIF packets that send the picture and its colours to GS memory as they are
const char *const FILE_NAME = "gage.tx2";
constexpr uint32_t FILE_SIZE_MAX = 1u << 20;
constexpr size_t FILE_HEADER = 16, ENTRY_SIZE = 16, TEXTURE_HEADER = 32, QUADWORD = 16;
constexpr uint32_t TEXTURES_MAX = 64;
constexpr uint32_t SIDE_MAX = 1024;
constexpr size_t COLOURS = 256;

constexpr uint64_t GIF_PACKED = 0, GIF_IMAGE = 2, GIF_ADDRESS_DATA = 0xE;
constexpr uint64_t GS_BITBLTBUF = 0x50, GS_TRXREG = 0x52;
constexpr uint32_t PSMCT32 = 0, PSMT8 = 0x13;

// Where the HUD's sprites find it (Hud_Load's TEX0s)
constexpr uint32_t FRAME_AT = 0x3640;

uint32_t read_u32(std::span<const uint8_t> bytes, size_t at) {
    return uint32_t(bytes[at]) | uint32_t(bytes[at + 1]) << 8 | uint32_t(bytes[at + 2]) << 16 |
           uint32_t(bytes[at + 3]) << 24;
}

uint64_t read_u64(std::span<const uint8_t> bytes, size_t at) {
    return uint64_t(read_u32(bytes, at)) | uint64_t(read_u32(bytes, at + 4)) << 32;
}

// One picture sent to GS memory
struct Transfer {
    uint32_t to = 0, format = 0, width = 0, height = 0;
    std::span<const uint8_t> data;
};

// A texture's transfers, in their order; what is cut short is left out
std::vector<Transfer> transfers_in(std::span<const uint8_t> texture) {
    std::vector<Transfer> found;
    Transfer next;
    size_t at = TEXTURE_HEADER;
    while (at + QUADWORD <= texture.size()) {
        const uint64_t tag = read_u64(texture, at), registers = read_u64(texture, at + 8);
        const size_t bytes = size_t(tag & 0x7FFF) * QUADWORD;
        const uint64_t kind = tag >> 58 & 3;
        at += QUADWORD;
        if (bytes == 0) {
            continue; // (padding, and the DMA tag between packets)
        }
        if (bytes > texture.size() - at) {
            break;
        }
        if (kind == GIF_PACKED && registers == GIF_ADDRESS_DATA) {
            for (size_t i = at; i < at + bytes; i += QUADWORD) {
                const uint64_t value = read_u64(texture, i), address = read_u64(texture, i + 8);
                if (address == GS_BITBLTBUF) {
                    next.to = uint32_t(value >> 32 & 0x3FFF);
                    next.format = uint32_t(value >> 56 & 0x3F);
                } else if (address == GS_TRXREG) {
                    next.width = uint32_t(value & 0xFFF);
                    next.height = uint32_t(value >> 32 & 0xFFF);
                }
            }
            at += bytes;
        } else if (kind == GIF_IMAGE) {
            next.data = texture.subspan(at, bytes);
            found.push_back(next);
            at += bytes;
        }
    }
    return found;
}

// A 256-entry CLUT is stored with entries 8-15 and 16-23 of every 32 swapped: where the colour of an index is
size_t colour_slot(size_t index) {
    return (index & ~size_t(0x18)) | (index & 0x08) << 1 | (index & 0x10) >> 1;
}

HudPicture picture_of(const Transfer &indices, const Transfer &colours) {
    const size_t texels = size_t(indices.width) * indices.height;
    if (indices.width == 0 || indices.height == 0 || indices.width > SIDE_MAX || indices.height > SIDE_MAX ||
        indices.data.size() < texels || colours.data.size() < COLOURS * 4) {
        return {};
    }
    HudPicture out;
    out.width = int(indices.width);
    out.height = int(indices.height);
    out.rgba.resize(texels * 4);
    for (size_t i = 0; i < texels; i++) {
        const std::span<const uint8_t> colour = colours.data.subspan(colour_slot(indices.data[i]) * 4, 4);
        std::copy_n(colour.begin(), 3, out.rgba.begin() + ptrdiff_t(i * 4));
        out.rgba[i * 4 + 3] = uint8_t(std::min(int(colour[3]) * 2, 255)); // (the GS's 0x80 is whole)
    }
    return out;
}

// The picture of the texture that goes to `to`; empty when it is not that one
HudPicture picture_at(std::span<const Transfer> transfers, uint32_t to) {
    const auto indices = std::ranges::find_if(
        transfers, [to](const Transfer &t) { return t.format == PSMT8 && t.to == to; });
    const auto colours = std::ranges::find(transfers, PSMCT32, &Transfer::format);
    return indices != transfers.end() && colours != transfers.end() ? picture_of(*indices, *colours) : HudPicture();
}

} // namespace

std::array<float, 4> HudPicture::at(float u, float v) const {
    if (empty()) {
        return {1, 1, 1, 1};
    }
    const float x = std::clamp(u - 0.5f, 0.0f, float(width - 1)), y = std::clamp(v - 0.5f, 0.0f, float(height - 1));
    const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, width - 1), y1 = std::min(y0 + 1, height - 1);
    const float across = x - float(x0), down = y - float(y0);
    std::array<float, 4> out;
    for (size_t c = 0; c < 4; c++) {
        auto texel = [&](int tx, int ty) {
            return float(rgba[(size_t(ty) * size_t(width) + size_t(tx)) * 4 + c]) / 255.0f;
        };
        out[c] = (texel(x0, y0) * (1 - across) + texel(x1, y0) * across) * (1 - down) +
                 (texel(x0, y1) * (1 - across) + texel(x1, y1) * across) * down;
    }
    return out;
}

std::optional<HudPicture> decode_hud_frame(const std::vector<uint8_t> &tx2) {
    if (tx2.size() < FILE_HEADER) {
        return std::nullopt;
    }
    const uint32_t count = read_u32(tx2, 4);
    if (count > TEXTURES_MAX || FILE_HEADER + size_t(count) * ENTRY_SIZE > tx2.size()) {
        return std::nullopt;
    }
    HudPicture frame;
    for (uint32_t i = 0; i < count; i++) {
        const size_t from = read_u32(tx2, FILE_HEADER + i * ENTRY_SIZE);
        const size_t next = i + 1 < count ? read_u32(tx2, FILE_HEADER + (i + 1) * ENTRY_SIZE) : tx2.size();
        if (from > next || next > tx2.size()) {
            return std::nullopt;
        }
        const std::vector<Transfer> transfers = transfers_in(std::span(tx2).subspan(from, next - from));
        if (frame.empty()) {
            frame = picture_at(transfers, FRAME_AT);
        }
    }
    return frame.empty() ? std::nullopt : std::optional(std::move(frame));
}

std::optional<HudPicture> load_hud_frame() {
    uint32_t lsn = 0, size = 0;
    if (!port_disc_find_member(FILE_NAME, &lsn, &size)) {
        return std::nullopt;
    }
    std::optional<HudPicture> frame;
    if (size > 0 && size <= FILE_SIZE_MAX) {
        const uint32_t sectors = (size + DISC_SECTOR_SIZE - 1) / DISC_SECTOR_SIZE;
        std::vector<uint8_t> bytes(size_t(sectors) * DISC_SECTOR_SIZE);
        if (port_disc_read(lsn, sectors, bytes.data())) {
            bytes.resize(size);
            frame = decode_hud_frame(bytes);
        }
    }
    if (!frame) {
        std::fprintf(stderr, "[ui] the disc's %s cannot be used: the pointer is drawn in plain colours\n", FILE_NAME);
        return HudPicture();
    }
    return frame;
}

} // namespace ui
