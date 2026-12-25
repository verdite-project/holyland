// A mod's title (port/include/port/mod_title.h). The picture takes the place of the three pieces the disc's title is made of, so that
// the game loads, fades and draws it as its own.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <picture.hpp>
#include <title_file.hpp>

extern "C" {
#include "port/mod_title.h"
#include "port/mods.h"
#include "port/platform.h"
}
#include "mod_files.hpp"
#include "mod_title.hpp"

namespace port::verdot {
namespace {

constexpr std::size_t kMostTitleFileBytes = std::size_t{1} << 20;
constexpr std::size_t kSectorBytes = 2048;
constexpr int kScreenWidth = 640, kScreenHeight = 448;
constexpr int kPieceHeight = 512; // the lowest 64 rows are under the screen

struct Piece {
    const char *member;
    int left, width;
};
constexpr std::array<Piece, 3> kPieces{{{"title/itimaie_00.tm2", 0, 256}, {"title/itimaie_01.tm2", 256, 256}, {"title/itimaie_02.tm2", 512, 128}}};

// The disc's texture files (work/src/game/gfx/texture.h): a header, and the pixels as red, green and blue of a byte each
constexpr std::size_t kHeaderBytes = 0x20, kTex0At = 0x10, kPixelBytes = 3;
constexpr std::uint64_t kPixels24 = 0x01; // TEX0's pixel format

PortModTitle title;
ModTitleMusic music;

void say(const PortMod &mod, const std::string &what) {
    std::fprintf(stderr, "[mods] %s: title.json: %s\n", mod.id, what.c_str());
}

std::optional<std::vector<unsigned char>> member_of_disc(const char *name) {
    std::uint32_t first = 0, size = 0;
    if (port_disc_find_member(name, &first, &size) == 0 || size == 0) {
        return std::nullopt;
    }
    const std::size_t sectors = (size + kSectorBytes - 1) / kSectorBytes;
    std::vector<unsigned char> out(sectors * kSectorBytes);
    if (port_disc_read(first, static_cast<std::uint32_t>(sectors), out.data()) == 0) {
        return std::nullopt;
    }
    out.resize(size);
    return out;
}

// The disc's file for a piece has 24-bit pixels and is as large as the piece
bool is_as_expected(const std::vector<unsigned char> &file, const Piece &piece) {
    std::uint64_t tex0 = 0;
    if (file.size() < kHeaderBytes + static_cast<std::size_t>(piece.width) * kPieceHeight * kPixelBytes) {
        return false;
    }
    std::memcpy(&tex0, file.data() + kTex0At, sizeof(tex0));
    return ((tex0 >> 20) & 0x3F) == kPixels24 && (1 << ((tex0 >> 26) & 0xF)) == piece.width && (1 << ((tex0 >> 30) & 0xF)) == kPieceHeight;
}

// `picture` is as wide as the screen and has the rows that are seen; those under them are black
void put_part(std::vector<unsigned char> &file, const ::verdot::Picture &picture, const Piece &piece) {
    unsigned char *to = file.data() + kHeaderBytes;
    std::fill_n(to, static_cast<std::size_t>(piece.width) * kPieceHeight * kPixelBytes, static_cast<unsigned char>(0));
    for (int y = 0; y < picture.height; y++) {
        for (int x = 0; x < piece.width; x++) {
            std::copy_n(&picture.rgba[(static_cast<std::size_t>(y) * picture.width + piece.left + x) * 4], kPixelBytes, to);
            to += kPixelBytes;
        }
    }
}

// What is wrong; "" when the disc now has the mod's picture. All three pieces or none.
std::string replace_picture(const std::string &file) {
    const auto bytes = bytes_of_mod_file(file, ::verdot::kMostPictureBytes);
    std::string problem = "there is no such file, or it is too large";
    const auto picture = bytes ? ::verdot::read_png(*bytes, problem) : std::nullopt;
    if (!picture) {
        return problem;
    }
    const ::verdot::Picture seen = ::verdot::for_screen(*picture, kScreenWidth, kScreenHeight);
    std::array<std::vector<unsigned char>, kPieces.size()> files;
    for (std::size_t i = 0; i < kPieces.size(); i++) {
        auto disc_file = member_of_disc(kPieces[i].member);
        if (!disc_file || !is_as_expected(*disc_file, kPieces[i])) {
            return "this disc's title is made another way, so its picture stays";
        }
        files[i] = std::move(*disc_file);
        put_part(files[i], seen, kPieces[i]);
    }
    for (std::size_t i = 0; i < kPieces.size(); i++) {
        if (port_disc_replace_member(kPieces[i].member, files[i].data(), static_cast<std::uint32_t>(files[i].size())) == 0) {
            return "the disc's picture could not be replaced";
        }
    }
    return "";
}

void take_title(const PortMod &mod, std::string_view json) {
    const auto [read, problems] = ::verdot::read_title(json);
    for (const std::string &problem : problems) {
        say(mod, problem);
    }
    if (!read) {
        return;
    }
    title.skips_logos = read->skips_logos ? 1 : 0;
    title.skips_opening = read->skips_opening ? 1 : 0;
    title.skips_ending = read->skips_ending ? 1 : 0;
    music = {read->music.empty() ? "" : std::string(mod.id) + "/" + read->music, read->loudness};
    if (!read->picture.empty()) {
        const std::string problem = replace_picture(std::string(mod.id) + "/" + read->picture);
        title.has_picture = problem.empty() ? 1 : 0;
        if (!problem.empty()) {
            say(mod, read->picture + ": " + problem);
        }
    }
}

} // namespace

const ModTitleMusic &mod_title_music() {
    return music;
}

extern "C" void port_mod_title_open(void) {
    for (int i = port_mods_count() - 1; i >= 0; i--) {
        const PortMod &mod = *port_mods_get(i);
        if (mod.applied == 0) {
            continue;
        }
        if (const auto json = bytes_of_mod_file(std::string(mod.id) + "/title.json", kMostTitleFileBytes)) {
            std::fprintf(stderr, "[mods] the title is as %s has it\n", mod.id);
            take_title(mod, {reinterpret_cast<const char *>(json->data()), json->size()});
            return;
        }
    }
}

extern "C" const PortModTitle *port_title_of_mod(void) {
    return &title;
}

extern "C" float port_title_picture_scale(void) {
    return title.has_picture != 0 ? 4.0F : 1.0F;
}

} // namespace port::verdot
