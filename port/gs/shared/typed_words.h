// The title's and game over's choices ("NEW GAME", "QUIT TO TITLE": white typewriter capitals on black, 256 x 64),
// made sharper. No font has these letters, so the game's own are kept: each picture is enlarged smoothly and its
// blurred edges are made firm, on the line where the game's are half white. The pictures of every disc and language
// are known by their indices.
//
// One thread at a time: nothing kept between calls.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "pcr_textures.h"

namespace pcr {

// How many times as fine across and down a sharper picture is than the game's
constexpr uint32_t typed_words_scale = 4;

// Whether a decoded texture has the shape of one of the pictures
bool may_be_typed_words(const DecodedTexture &texture);

// One of the pictures made typed_words_scale times as fine, rows top down: colours is its own (the sampler's RGBA8).
// Empty when the texture is not one of them.
std::vector<uint32_t> sharper_typed_words(const DecodedTexture &texture, std::span<const uint32_t> colours);

// sharper_typed_words without the check against the discs' pictures: white words on black from column words_x0 on;
// what is left of it (the game over's button beside ":OK") is only enlarged
std::vector<uint32_t> firmed_words(std::span<const uint32_t> colours, uint32_t width, uint32_t height,
                                   uint32_t words_x0);

} // namespace pcr
