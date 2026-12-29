// The game's pictures made finer (finer_pictures.h).
#include "finer_pictures.h"

#include <algorithm>
#include <array>
#include <bit>

#include "button_pictures.h"
#include "font_sheet.h"
#include "rows_apart.h"
#include "text_pictures.h"
#include "typed_words.h"

namespace pcr {
namespace {

std::vector<uint32_t> font_sheet_colours(const DecodedTexture &texture, std::span<const uint32_t> colours,
                                         std::span<const uint32_t, 256> clut, std::string_view) {
    return sharper_font_sheet(texture, colours, clut); // (known by its cells on every disc)
}

std::vector<uint32_t> text_picture_colours(const DecodedTexture &texture, std::span<const uint32_t> colours,
                                           std::span<const uint32_t, 256>, std::string_view disc) {
    return sharper_text_picture(texture, colours, disc);
}

std::vector<uint32_t> typed_word_colours(const DecodedTexture &texture, std::span<const uint32_t> colours,
                                         std::span<const uint32_t, 256>, std::string_view) {
    return sharper_typed_words(texture, colours); // (known by its indices on every disc)
}

struct Kind {
    bool (*may_be)(const DecodedTexture &);
    std::vector<uint32_t> (*make)(const DecodedTexture &, std::span<const uint32_t>, std::span<const uint32_t, 256>,
                                  std::string_view disc);
    uint32_t scale;
};

bool may_be_font_sheet(const DecodedTexture &texture) {
    return texture.kind == TexelKind::Index8 && texture.width_px == 512 && texture.height_px == 512 &&
           texture.levels == 1;
}

constexpr std::array<Kind, 3> kinds = {{
    {may_be_font_sheet, font_sheet_colours, font_sheet_scale},
    {may_be_text_picture, text_picture_colours, text_picture_scale},
    {may_be_typed_words, typed_word_colours, typed_words_scale},
}};

uint32_t channel(uint32_t colour, uint32_t c) {
    return (colour >> (8 * c)) & 0xFF;
}

} // namespace

uint64_t FinerAsked::hash() const {
    uint64_t h = (sharp_font ? 0x5BD1E995ull : 0) ^ buttons.hash();
    for (char c : disc) { // (each disc's words are its own)
        h = (h ^ uint8_t(c)) * 0x100000001b3ull;
    }
    return h;
}

bool may_be_finer(const DecodedTexture &texture, const FinerAsked &asked) {
    return (asked.buttons.redrawn() && may_have_buttons(texture)) ||
           (asked.sharp_font &&
            std::any_of(kinds.begin(), kinds.end(), [&](const Kind &k) { return k.may_be(texture); }));
}

namespace {

FinerPicture made_by_a_kind(const DecodedTexture &texture, std::span<const uint32_t> colours,
                            std::span<const uint32_t, 256> clut, std::string_view disc) {
    for (const Kind &k : kinds) {
        if (!k.may_be(texture)) {
            continue;
        }
        std::vector<uint32_t> made = k.make(texture, colours, clut, disc);
        if (!made.empty()) {
            return {std::move(made), k.scale};
        }
    }
    return {};
}

} // namespace

FinerPicture finer_picture(const DecodedTexture &texture, std::span<const uint32_t> colours,
                           std::span<const uint32_t, 256> clut, const FinerAsked &asked) {
    FinerPicture made = asked.sharp_font ? made_by_a_kind(texture, colours, clut, asked.disc) : FinerPicture{};
    if (!asked.buttons.redrawn() || !may_have_buttons(texture) || !has_buttons(texture)) {
        return made;
    }
    // (the buttons drawn over what a kind made, or over the picture enlarged when no kind knows it)
    if (made.colours.empty()) {
        made = {enlarged_as_read(colours, texture.width_px, texture.height_px, button_picture_scale),
                button_picture_scale};
    }
    if (made.scale == button_picture_scale) {
        draw_buttons(texture, colours, made.colours, asked.buttons);
    }
    return made;
}

namespace {

// Where a fine pixel's middle lies between two of a line of size: the two, and how far from the first to the second in
// units of 1 / (2 scale)
struct Between {
    uint32_t first, second, weight;
};
Between between(uint32_t fine, uint32_t size, uint32_t scale) {
    const int32_t k = int32_t(scale);
    // (the coarse place of the fine pixel's middle, less half a pixel, in units of 1 / (2k))
    const int32_t at = int32_t(2 * fine + 1) - k;
    const int32_t first = at < 0 ? -1 : at / (2 * k);
    auto clamped = [size](int32_t v) { return uint32_t(std::clamp(v, 0, int32_t(size) - 1)); };
    return {clamped(first), clamped(first + 1), uint32_t(at - first * 2 * k)};
}

} // namespace

std::vector<uint32_t> enlarged_as_read(std::span<const uint32_t> colours, uint32_t width, uint32_t height,
                                       uint32_t scale) {
    const uint32_t fine_w = width * scale, fine_h = height * scale;
    std::vector<uint32_t> out(size_t(fine_w) * fine_h);
    std::vector<Between> across(fine_w);
    for (uint32_t fx = 0; fx < fine_w; fx++) {
        across[fx] = between(fx, width, scale);
    }
    // (a row of the picture made wide: its channels apart, 2 scale times what they are)
    const size_t row_channels = size_t(fine_w) * 4;
    auto widen = [&](uint32_t y, uint16_t *to) {
        const uint32_t *in = colours.data() + size_t(y) * width;
        for (uint32_t fx = 0; fx < fine_w; fx++) {
            const Between &b = across[fx];
            const uint32_t first = in[b.first], second = in[b.second];
            for (uint32_t c = 0; c < 4; c++) {
                to[fx * 4 + c] = uint16_t(channel(first, c) * (2 * scale - b.weight) + channel(second, c) * b.weight);
            }
        }
    };
    const uint32_t whole = 4 * scale * scale;
    const uint32_t shift = std::has_single_bit(whole) ? uint32_t(std::countr_zero(whole)) : 0;
    // (the scale's fine rows of one of the picture's rows at a time: they lie between it and the rows beside it)
    each_row_apart(height, [&](uint32_t y) {
        const std::array<uint32_t, 3> rows = {y > 0 ? y - 1 : 0, y, std::min(y + 1, height - 1)};
        std::vector<uint16_t> wide(row_channels * rows.size());
        for (size_t i = 0; i < rows.size(); i++) {
            widen(rows[i], wide.data() + row_channels * i);
        }
        for (uint32_t fy = y * scale; fy < (y + 1) * scale; fy++) {
            const Between b = between(fy, height, scale);
            const uint16_t *top = wide.data() + (b.first == y ? row_channels : 0);
            const uint16_t *bottom = wide.data() + (b.second == y ? row_channels : row_channels * 2);
            const uint32_t up = 2 * scale - b.weight, down = b.weight;
            uint8_t *to = reinterpret_cast<uint8_t *>(out.data() + size_t(fy) * fine_w); // (RGBA8 in memory's order)
            for (size_t i = 0; i < row_channels; i++) {
                const uint32_t sum = top[i] * up + bottom[i] * down + whole / 2;
                to[i] = uint8_t(shift ? sum >> shift : sum / whole);
            }
        }
    });
    return out;
}

} // namespace pcr
