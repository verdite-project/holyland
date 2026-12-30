// The title's and game over's choices made sharper (typed_words.h).
#include "typed_words.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "finer_pictures.h"

namespace pcr {
namespace {

constexpr uint32_t k = typed_words_scale;

// A picture: the FNV-1a of its indices, and the column its words begin at (0: nothing beside them). Listed from the
// discs' title/title_menu*.tm2 and title/gameover_*.tm2; one several languages share is there once.
struct Known {
    uint64_t indices_hash;
    uint32_t words_x0;
};
constexpr Known known[] = {
    {0x5e86debba9c2e1f1, 0}, // SLUS-20318 en, gameover_load
    {0x939e1bd77fd24c02, 52}, // SLUS-20318 en, gameover_ok
    {0x38e417ea301044e4, 0}, // SLUS-20318 en, gameover_quit
    {0x4d85c76db7f702b7, 0}, // SLUS-20318 en, title_menu1
    {0x1c730a401d2a60c5, 0}, // SLUS-20318 en, title_menu2
    {0x2ec34b583b935832, 0}, // SLUS-20318 en, title_menu3
    {0xd28c35f15dbb2a9a, 0}, // SLUS-20318 en, title_menu4
    {0x4d08f425e6c12c8b, 0}, // SLUS-20318 en, title_menu5
    {0x32e2d674f8f03429, 0}, // SLES-50920 en, title_menu1
    {0x8c8ebeabae42548b, 0}, // SLES-50920 fr, gameover_load
    {0x684da004ec26f6cc, 52}, // SLES-50920 fr, gameover_ok
    {0xc713fb9bf383b869, 0}, // SLES-50920 fr, gameover_quit
    {0xfcf9dc585ed41167, 0}, // SLES-50920 fr, title_menu1
    {0xa11cc7046994dbf6, 0}, // SLES-50920 fr, title_menu2
    {0x12b1dc5a0c0bf7a8, 0}, // SLES-50920 fr, title_menu3
    {0xd199fde407ec7fc1, 0}, // SLES-50920 fr, title_menu4
    {0x22c17b7224da956a, 0}, // SLES-50920 fr, title_menu5
    {0x370cf12232cccf13, 0}, // SLES-50920 de, gameover_load
    {0x85286b6f6baf3c51, 0}, // SLES-50920 de, gameover_quit
    {0xdb3ce99723fc598c, 0}, // SLES-50920 de, title_menu1
    {0x9db9a7d34782f1cd, 0}, // SLES-50920 de, title_menu2
    {0xd8d8cd5ac85840f7, 0}, // SLES-50920 de, title_menu4
    {0x3872cc02869c91b7, 0}, // SLES-50920 de, title_menu5
    {0x04d8071490e9c184, 0}, // SLES-50920 it, gameover_load
    {0xccfa3003d54104bc, 0}, // SLES-50920 it, gameover_quit
    {0x76fb36806fe0c2b8, 0}, // SLES-50920 it, title_menu1
    {0x7c32dc411f7383b8, 0}, // SLES-50920 it, title_menu2
    {0x35c7e21e4a7145d7, 0}, // SLES-50920 it, title_menu3
    {0x5073be551fbdb877, 0}, // SLES-50920 it, title_menu4
    {0x8fc146b861d44a99, 0}, // SLES-50920 it, title_menu5
    {0x93c73203714bdde9, 0}, // SLES-50920 es, gameover_load
    {0x901cca6583901b1c, 0}, // SLES-50920 es, gameover_quit
    {0x6cd5abada2f6ef70, 0}, // SLES-50920 es, title_menu1
    {0xb9cc58fe7c3a52e0, 0}, // SLES-50920 es, title_menu2
    {0x6e956d5e6f7deb3a, 0}, // SLES-50920 es, title_menu3
    {0xb92fafd5c935162e, 0}, // SLES-50920 es, title_menu4
    {0xce310e9dca553a93, 0}, // SLES-50920 es, title_menu5
    {0x203719e7185a4dfa, 52}, // SLPS-25057 ja, gameover_ok
    {0x68d5356533d344c0, 0}, // SLPS-25057 ja, title_menu4
    {0x0ec334393cf4396f, 0}, // SLPS-25057 ja, title_menu5
};

const Known *find_known(const DecodedTexture &texture) {
    uint64_t h = 0xcbf29ce484222325ull;
    const size_t n = size_t(texture.width_px) * texture.height_px;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ texture.indices[i]) * 0x100000001b3ull;
    }
    const Known *found = std::find_if(std::begin(known), std::end(known),
                                      [h](const Known &p) { return p.indices_hash == h; });
    return found != std::end(known) ? found : nullptr;
}

// Mitchell and Netravali's cubic: smooth enough that an enlarged slanted stroke has no steps
float cubic(float x) {
    x = std::abs(x);
    if (x < 1) {
        return (7 * x * x * x - 12 * x * x + 16.0f / 3) / 6;
    }
    return x < 2 ? (-7.0f / 3 * x * x * x + 12 * x * x - 20 * x + 32.0f / 3) / 6 : 0;
}

// The four texels a finer texel's middle is read from, the first of them `first` (it may lie before the line)
struct Reads {
    int32_t first;
    std::array<float, 4> weights;
};
Reads reads_at(uint32_t fine) {
    const float at = (float(fine) + 0.5f) / k - 0.5f;
    Reads r = {int32_t(std::floor(at)) - 1, {}};
    for (int32_t i = 0; i < 4; i++) {
        r.weights[size_t(i)] = cubic(at - float(r.first + i));
    }
    return r;
}

float level_of(uint32_t colour) {
    return float(std::max({colour & 0xFF, colour >> 8 & 0xFF, colour >> 16 & 0xFF}));
}

// How much of a finer texel the ink covers, from the enlarged picture's level there (1: the ink's): an edge a finer
// texel or so wide about the half
float covered(float level) {
    constexpr float half_width = 0.12f;
    const float t = std::clamp((level - 0.5f + half_width) / (2 * half_width), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

} // namespace

bool may_be_typed_words(const DecodedTexture &texture) {
    return texture.kind == TexelKind::Index8 && texture.levels == 1 && texture.height_px == 64 &&
           (texture.width_px == 256 || texture.width_px == 128) &&
           texture.indices.size() >= size_t(texture.width_px) * texture.height_px;
}

std::vector<uint32_t> firmed_words(std::span<const uint32_t> colours, uint32_t width, uint32_t height,
                                   uint32_t words_x0) {
    std::vector<uint32_t> fine = enlarged_as_read(colours, width, height, k);
    const uint32_t fine_w = width * k, fine_h = height * k;
    float ink = 0;
    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = words_x0; x < width; x++) {
            ink = std::max(ink, level_of(colours[size_t(y) * width + x]));
        }
    }
    if (ink <= 0) {
        return fine;
    }
    // (the levels made wide, a row of the game's at a time, then read down)
    std::vector<float> wide(size_t(fine_w) * height);
    for (uint32_t fx = words_x0 * k; fx < fine_w; fx++) {
        const Reads r = reads_at(fx);
        for (uint32_t y = 0; y < height; y++) {
            float sum = 0;
            for (int32_t i = 0; i < 4; i++) {
                const uint32_t x = uint32_t(std::clamp(r.first + i, int32_t(words_x0), int32_t(width) - 1));
                sum += r.weights[size_t(i)] * level_of(colours[size_t(y) * width + x]);
            }
            wide[size_t(y) * fine_w + fx] = sum / ink;
        }
    }
    for (uint32_t fy = 0; fy < fine_h; fy++) {
        const Reads r = reads_at(fy);
        for (uint32_t fx = words_x0 * k; fx < fine_w; fx++) {
            float sum = 0;
            for (int32_t i = 0; i < 4; i++) {
                const uint32_t y = uint32_t(std::clamp(r.first + i, 0, int32_t(height) - 1));
                sum += r.weights[size_t(i)] * wide[size_t(y) * fine_w + fx];
            }
            const uint32_t grey = uint32_t(std::lround(covered(sum) * ink));
            uint32_t &texel = fine[size_t(fy) * fine_w + fx];
            texel = (texel & 0xFF000000u) | grey << 16 | grey << 8 | grey;
        }
    }
    return fine;
}

std::vector<uint32_t> sharper_typed_words(const DecodedTexture &texture, std::span<const uint32_t> colours) {
    if (!may_be_typed_words(texture) || colours.size() < size_t(texture.width_px) * texture.height_px) {
        return {};
    }
    const Known *picture = find_known(texture);
    return picture ? firmed_words(colours, texture.width_px, texture.height_px, picture->words_x0)
                   : std::vector<uint32_t>{};
}

} // namespace pcr
