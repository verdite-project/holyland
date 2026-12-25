// Pictures made into the texture packets of a map: 8 bits a pixel with 256 colours each, where the game's own maps keep
// theirs in the GS's memory. No disc, no globals. Any thread.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "map_contents.hpp"
#include "map_textures.hpp"

namespace port::map {

// When a picture is in the GS's memory: the rooms drawn late (water, glass) have a part of it of their own
enum class TextureUse { rooms, late_rooms };

struct PackRequest {
    const Picture *picture = nullptr;
    TextureUse use = TextureUse::rooms;
};

struct TexturePack {
    std::array<Blob, MapContents::kTexturePackets> packets;
    std::vector<std::uint64_t> tex0; // for each request, what its surfaces are drawn with
    int halvings = 0;                // how often the largest pictures were halved until all fitted
};

// The most pixels all the pictures may have together, and the most pictures
inline constexpr std::size_t kTexturePixels = std::size_t{0xE00} * 256, kTexturePictures = 80;

// Sides that are not powers of two from 16 to 512 are scaled to the next one; the largest are halved until all fit.
// nullopt with *error: more than kTexturePictures.
std::optional<TexturePack> pack_textures(std::span<const PackRequest> requests, std::string *error);

// ---- One picture, for who packs it another way ---------------------------------------------------------------------
using Rgba = std::array<std::uint8_t, 4>;

struct IndexedPicture {
    std::vector<Rgba> colours; // at most 256
    std::vector<std::uint8_t> pixels;
};
IndexedPicture with_256_colours(const Picture &picture);
Picture scaled_picture(const Picture &from, std::uint32_t width, std::uint32_t height);
// The GS's alpha, 128 solid
std::uint32_t gs_alpha(std::uint8_t alpha);
// Where colour `entry` of a palette of 256 lies, in an upload of 16 by 16 pixels
std::uint32_t palette_place(std::uint32_t entry);

} // namespace port::map
