// The PC renderer's textures from their uploads (pcr_textures.h): the page-ownership table of which upload owns
// each block of VRAM, with the state of its own, and the GS's CLUT load.
#include "pcr_textures.h"

#include <algorithm>
#include <bitset>
#include <cstring>
#include <list>
#include <type_traits>
#include <unordered_map>

#include "gsn_vram.h"

namespace pcr {
namespace {

constexpr uint32_t kBlocks = GSN_VRAM_BYTES / 256;
constexpr uint32_t kBlocksPerPage = 32;
constexpr uint32_t kPages = kBlocks / kBlocksPerPage;
constexpr uint32_t kClutPage = kPages;  // (the CLUT buffer's entries, as a page for the signatures)
constexpr uint32_t kClutBlock = kBlocks; // (and as a block for the watch of a stretch's reads and writes)
constexpr uint32_t kWrap = 2048;       // (a transfer's and a buffer's coordinates wrap here)
constexpr uint32_t kMaxLevels = 7;
constexpr uint32_t kMaxSizeLog2 = 10;
constexpr uint32_t kNoBlock = UINT32_MAX;

uint32_t field(uint64_t v, int at, int count) {
    return uint32_t((v >> at) & ((uint64_t(1) << count) - 1));
}

bool is_16bit(uint32_t psm) {
    return psm == GSN_PSMCT16 || psm == GSN_PSMCT16S || psm == GSN_PSMZ16 || psm == GSN_PSMZ16S;
}

bool is_palette(uint32_t psm) {
    return psm == GSN_PSMT8 || psm == GSN_PSMT4 || psm == GSN_PSMT8H || psm == GSN_PSMT4HL || psm == GSN_PSMT4HH;
}

bool has_256_entries(uint32_t psm) {
    return psm == GSN_PSMT8 || psm == GSN_PSMT8H;
}

// A page of a format: this many pixels across and down
uint32_t page_width_px(uint32_t psm) {
    return psm == GSN_PSMT8 || psm == GSN_PSMT4 ? 128 : 64;
}

uint32_t page_height_px(uint32_t psm) {
    if (psm == GSN_PSMT4) {
        return 128;
    }
    return psm == GSN_PSMT8 || is_16bit(psm) ? 64 : 32;
}

uint32_t block_width_px(uint32_t psm) {
    return psm == GSN_PSMT4 ? 32 : psm == GSN_PSMT8 || is_16bit(psm) ? 16 : 8;
}

uint32_t block_height_px(uint32_t psm) {
    return psm == GSN_PSMT8 || psm == GSN_PSMT4 ? 16 : 8;
}

// ---- Nibbles of a block ---------------------------------------------------------------------------
// Which nibbles of a block's 64 words: bit w * 8 + n is nibble n (bits 4n..4n+3) of word w
using Cover = std::array<uint64_t, 8>;

constexpr uint8_t kLowParts = 0x3F, kTopParts = 0xC0; // (the nibbles of the low 24 bits, of the top byte)

// Every bit of a block
bool all(const Cover &c) {
    return std::all_of(c.begin(), c.end(), [](uint64_t word) { return word == ~uint64_t(0); });
}

bool any(const Cover &c) {
    return (c[0] | c[1] | c[2] | c[3] | c[4] | c[5] | c[6] | c[7]) != 0;
}

Cover both(const Cover &a, const Cover &b) {
    Cover c;
    for (size_t i = 0; i < c.size(); i++) {
        c[i] = a[i] & b[i];
    }
    return c;
}

// The nibbles of any word the cover has
uint8_t word_parts_in(const Cover &c) {
    uint64_t f = c[0] | c[1] | c[2] | c[3] | c[4] | c[5] | c[6] | c[7];
    f |= f >> 32;
    f |= f >> 16;
    f |= f >> 8;
    return uint8_t(f);
}

// The nibbles of each word a format's pixels own
uint8_t word_parts(uint32_t psm) {
    switch (psm) {
    case GSN_PSMCT24:
    case GSN_PSMZ24:
        return kLowParts;
    case GSN_PSMT8H:
        return kTopParts;
    case GSN_PSMT4HL:
        return 0x40;
    case GSN_PSMT4HH:
        return 0x80;
    default:
        return 0xFF;
    }
}

// The nibbles of its word the pixel at byte `at` of a block owns (nibble: gsn_vram_offset's)
uint8_t pixel_parts(uint32_t psm, uint32_t at, int nibble) {
    if (is_16bit(psm)) {
        return (at & 2) ? 0xF0 : 0x0F;
    }
    if (psm == GSN_PSMT8) {
        return uint8_t(3u << ((at & 3) * 2));
    }
    if (psm == GSN_PSMT4) {
        return uint8_t(1u << ((at & 3) * 2 + (nibble > 0 ? 1 : 0)));
    }
    return word_parts(psm);
}

// ---- Rectangles of VRAM ---------------------------------------------------------------------------
// A rectangle as the GS has it: its fields in their registers' widths, its corner wrapped, no wider or
// taller than the wrap (past that its pixels are those it has already)
VramRect wrapped(VramRect r) {
    r.bp &= 0x3FFF;
    r.bw &= 0x3F;
    r.x %= kWrap;
    r.y %= kWrap;
    r.width_px = std::min(r.width_px, kWrap);
    r.height_px = std::min(r.height_px, kWrap);
    return r;
}

// Visits the blocks a wrapped rectangle's pixels are in: visit(block, x, y) with the block's first pixel in
// the rectangle's coordinates (not wrapped); visit returns false to stop
template <class Visit> void each_block(const VramRect &r, Visit &&visit) {
    uint32_t bx = block_width_px(r.psm), by = block_height_px(r.psm);
    for (uint32_t y = r.y / by * by; y < r.y + r.height_px; y += by) {
        for (uint32_t x = r.x / bx * bx; x < r.x + r.width_px; x += bx) {
            uint32_t block = (gsn_vram_offset(r.psm, r.bp, r.bw, x % kWrap, y % kWrap, nullptr) / 256) % kBlocks;
            if (!visit(block, x, y)) {
                return;
            }
        }
    }
}

// For each pixel of a block, a row after another: its word of the block, and the nibbles of the word it owns. The same
// for every block of a format
struct PixelNibbles {
    uint8_t word = 0, parts = 0;
};
using BlockNibbles = std::array<PixelNibbles, 512>; // (PSMT4's 32 x 16 the most)
using FormatNibbles = std::array<BlockNibbles, 64>;
// (made at its first use, after pcr_open's atexit: with a destructor it would be freed while kf4-pc still draws)
static_assert(std::is_trivially_destructible_v<FormatNibbles>);
const BlockNibbles &nibbles_of(uint32_t psm) {
    static const FormatNibbles of_format = [] {
        FormatNibbles made{};
        for (uint32_t format = 0; format < made.size(); format++) {
            const uint32_t across = gsn_psm_valid(format) ? block_width_px(format) : 0;
            for (uint32_t i = 0; across != 0 && i < across * block_height_px(format); i++) {
                int nibble = -1;
                const uint32_t at = gsn_vram_offset(format, 0, 2, i % across, i / across, &nibble);
                made[format][i] = {uint8_t(at / 4), pixel_parts(format, at, nibble)};
            }
        }
        return made;
    }();
    return of_format[psm & 63];
}

// The nibbles of the block at (x, y) (each_block's) that the rectangle's pixels are
Cover cover_in_block(const VramRect &r, uint32_t x, uint32_t y) {
    uint32_t bx = block_width_px(r.psm), by = block_height_px(r.psm);
    Cover c{};
    if (x >= r.x && x + bx <= r.x + r.width_px && y >= r.y && y + by <= r.y + r.height_px) {
        c.fill(uint64_t(word_parts(r.psm)) * 0x0101010101010101ull);
        return c;
    }
    const BlockNibbles &nibbles = nibbles_of(r.psm);
    for (uint32_t py = std::max(y, r.y); py < std::min(y + by, r.y + r.height_px); py++) {
        for (uint32_t px = std::max(x, r.x); px < std::min(x + bx, r.x + r.width_px); px++) {
            const PixelNibbles &pixel = nibbles[(py - y) * bx + (px - x)];
            c[pixel.word / 8] |= uint64_t(pixel.parts) << (pixel.word % 8 * 8);
        }
    }
    return c;
}

// ---- Hashing --------------------------------------------------------------------------------------
uint64_t mix(uint64_t h, uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ (h >> 29);
}

// (four words at a time in four lanes of their own, so the multiplies do not wait on each other, then the lanes and the
// rest; only ever compared with itself: an upload's chunk looked up)
uint64_t hash_bytes(uint64_t h, std::span<const uint8_t> bytes) {
    size_t i = 0;
    if (bytes.size() >= 32) {
        uint64_t lane[4] = {h, h ^ 0x6A09E667F3BCC908ull, h ^ 0xBB67AE8584CAA73Bull, h ^ 0x3C6EF372FE94F82Bull};
        for (; i + 32 <= bytes.size(); i += 32) {
            for (int k = 0; k < 4; k++) {
                uint64_t v;
                memcpy(&v, bytes.data() + i + 8 * k, 8);
                lane[k] = mix(lane[k], v);
            }
        }
        h = mix(mix(mix(lane[0], lane[1]), lane[2]), lane[3]);
    }
    for (; i + 8 <= bytes.size(); i += 8) {
        uint64_t v;
        memcpy(&v, bytes.data() + i, 8);
        h = mix(h, v);
    }
    for (; i < bytes.size(); i++) {
        h = mix(h, bytes[i]);
    }
    return mix(h, bytes.size());
}

// ---- Texels ---------------------------------------------------------------------------------------
// A pixel as gsn_vram_read gives it, as the texture's RGBA8 (pcr_textures.h, DecodedTexture)
uint32_t rgba_of(uint32_t psm, uint32_t v) {
    if (is_16bit(psm)) {
        uint32_t r = (v & 0x1F) << 3, g = ((v >> 5) & 0x1F) << 3, b = ((v >> 10) & 0x1F) << 3;
        uint32_t a = (v & 0x8000) ? 0xFF : 0;
        return r | g << 8 | b << 16 | a << 24;
    }
    if (psm == GSN_PSMCT24 || psm == GSN_PSMZ24) {
        return v & 0xFFFFFF;
    }
    return v;
}

uint32_t clut_psm(uint32_t cpsm) {
    return cpsm == 0 ? GSN_PSMCT32 : cpsm == 2 ? GSN_PSMCT16 : GSN_PSMCT16S;
}

// The rectangle a CLUT load reads (CSM1: 16 x 16 or 8 x 2 at the buffer's corner; CSM2: TEXCLUT's line)
VramRect clut_rect(uint64_t tex0, uint64_t texclut) {
    uint32_t psm = field(tex0, 20, 6), cbp = field(tex0, 37, 14), gpsm = clut_psm(field(tex0, 51, 4));
    bool eight = has_256_entries(psm);
    if (field(tex0, 55, 1) == 0) {
        return {cbp, 1, gpsm, 0, 0, eight ? 16u : 8u, eight ? 16u : 2u};
    }
    return {cbp, field(texclut, 0, 6), gpsm, field(texclut, 6, 6) * 16, field(texclut, 12, 10), eight ? 256u : 16u, 1};
}

// The entries a CLUT load reads from a VRAM, as its format has them (CSM1: entries 8-15 and 16-23 of each
// 32 swapped)
std::array<uint32_t, 256> read_clut_entries(const uint8_t *vram, uint64_t tex0, uint64_t texclut) {
    std::array<uint32_t, 256> values{};
    VramRect r = clut_rect(tex0, texclut);
    bool eight = has_256_entries(field(tex0, 20, 6));
    if (field(tex0, 55, 1) != 0) {
        gsn_vram_read_row(vram, r.psm, r.bp, r.bw, r.x, r.y, r.width_px, values.data());
        return values;
    }
    std::array<uint32_t, 256> grid{};
    for (uint32_t y = 0; y < r.height_px; y++) {
        gsn_vram_read_row(vram, r.psm, r.bp, 1, 0, y, r.width_px, grid.data() + y * r.width_px);
    }
    uint32_t entries = eight ? 256 : 16;
    for (uint32_t i = 0; i < entries; i++) {
        values[i] = grid[eight ? ((i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)) : i];
    }
    return values;
}

// Where entry i of a load lands in the CLUT buffer's 512 halfwords: CT32's low half here, high half 256 on
uint32_t clut_halfword(uint64_t tex0, uint32_t i) {
    bool eight = has_256_entries(field(tex0, 20, 6));
    uint32_t csa = field(tex0, 56, 5);
    if (field(tex0, 51, 4) == 0) {
        return eight ? i : ((csa & 15) * 16 + i) & 0xFF;
    }
    return eight ? i : (csa * 16 + i) & 0x1FF;
}

struct WordsHash {
    size_t operator()(const std::vector<uint64_t> &words) const {
        uint64_t h = 0;
        for (uint64_t w : words) {
            h = mix(h, w);
        }
        return size_t(h);
    }
};

struct KeyHash {
    size_t operator()(const TextureKey &k) const {
        return size_t(k.hash());
    }
};

// Visits the pages a rectangle's pixels are in (a page may be visited more than once): visit(page)
template <class Visit> void each_page(const VramRect &rect, Visit &&visit) {
    VramRect r = rect;
    if (!gsn_psm_valid(r.psm)) {
        r.psm = GSN_PSMCT32;
    }
    r = wrapped(r);
    if (r.width_px == 0 || r.height_px == 0) {
        return;
    }
    if (r.bp % kBlocksPerPage != 0) {
        each_block(r, [&](uint32_t block, uint32_t, uint32_t) {
            visit(block / kBlocksPerPage);
            return true;
        });
        return;
    }
    // (a pixel's page is the base's, on by its row of pages and its column, as gsn_vram.c's pixel_nibble has it: the
    // blocks within a page, the Z formats' arrangement too, stay in it)
    uint32_t pw = page_width_px(r.psm), ph = page_height_px(r.psm);
    uint32_t stride = pw == 128 ? r.bw >> 1 : r.bw;
    for (uint32_t y = r.y / ph * ph; y < r.y + r.height_px; y += ph) {
        for (uint32_t x = r.x / pw * pw; x < r.x + r.width_px; x += pw) {
            visit((r.bp / kBlocksPerPage + y % kWrap / ph * stride + x % kWrap / pw) % kPages);
        }
    }
}

} // namespace

std::bitset<512> pages_of(const VramRect &rect) {
    std::bitset<kPages> pages;
    each_page(rect, [&](uint32_t page) { pages.set(page); });
    return pages;
}

uint64_t TextureKey::hash() const {
    uint64_t h = mix(0, uint64_t(tbp) | uint64_t(tbw) << 14 | uint64_t(psm) << 20 | uint64_t(tw_log2) << 26 |
                            uint64_t(th_log2) << 30 | uint64_t(levels) << 34);
    h = mix(h, uint64_t(read_cols) | uint64_t(read_rows) << 32);
    for (uint32_t l = 1; l < levels && l < kMaxLevels; l++) {
        h = mix(h, uint64_t(level_tbp[l]) | uint64_t(level_tbw[l]) << 14);
    }
    for (uint64_t id : chunks) {
        h = mix(h, id);
    }
    return h;
}

uint32_t DecodedTexture::level_width(uint32_t level) const {
    return std::max(1u, width_px >> level);
}

uint32_t DecodedTexture::level_height(uint32_t level) const {
    return std::max(1u, height_px >> level);
}

std::vector<uint32_t> colour_texels(const DecodedTexture &texture, uint32_t psm, const ClutColours &clut, uint64_t texa,
                                    std::vector<uint32_t> memory) {
    std::vector<uint32_t> out = std::move(memory);
    if (texture.kind == TexelKind::Index8) {
        out.resize(texture.indices.size());
        for (size_t i = 0; i < out.size(); i++) {
            out[i] = clut.rgba[texture.indices[i]];
        }
        return out;
    }
    out = texture.rgba;
    bool ct24 = psm == 0x01 || psm == 0x31;
    bool ct16 = psm == 0x02 || psm == 0x0A || psm == 0x32 || psm == 0x3A;
    if (!ct24 && !ct16) {
        return out;
    }
    uint32_t ta0 = uint32_t(texa & 0xFF), ta1 = uint32_t((texa >> 32) & 0xFF);
    bool aem = ((texa >> 15) & 1) != 0;
    for (uint32_t &c : out) {
        uint32_t rgb = c & 0xFFFFFFu;
        if (ct16 && (c >> 24) != 0) {
            c = rgb | ta1 << 24;
        } else {
            c = rgb | (aem && rgb == 0 ? 0u : ta0) << 24;
        }
    }
    return out;
}

// ---- The store's state ----------------------------------------------------------------------------
namespace {

// The rectangles of an upload's pixels: its whole rows, then the row it ended in the middle of
std::array<VramRect, 2> upload_rects(const TransferRegs &regs, uint64_t pixels) {
    VramRect whole{field(regs.bitbltbuf, 32, 14), field(regs.bitbltbuf, 48, 6), field(regs.bitbltbuf, 56, 6),
                   field(regs.trxpos, 32, 11),    field(regs.trxpos, 48, 11),   field(regs.trxreg, 0, 12),
                   0};
    uint32_t width = whole.width_px;
    VramRect rest = whole;
    whole.height_px = uint32_t(pixels / width);
    rest.y += whole.height_px;
    rest.width_px = uint32_t(pixels % width);
    rest.height_px = 1;
    return {wrapped(whole), wrapped(rest)};
}

// The rectangle an upload's pixels were sent to, its corner not wrapped
VramRect sent_to(const TransferRegs &regs) {
    return {field(regs.bitbltbuf, 32, 14), field(regs.bitbltbuf, 48, 6), field(regs.bitbltbuf, 56, 6),
            field(regs.trxpos, 32, 11),    field(regs.trxpos, 48, 11),   field(regs.trxreg, 0, 12),
            field(regs.trxreg, 32, 12)};
}

// A block an upload's pixels are in: every nibble its format has there, or those of one of its part covers
struct BlockTaken {
    static constexpr uint16_t whole = 0xFFFF;
    uint16_t block = 0;
    uint16_t part = whole; // (which of BlocksTaken::parts)
};
struct BlocksTaken {
    std::vector<uint16_t> pages;    // (those it fills, every nibble of every block)
    std::vector<BlockTaken> blocks; // (the blocks of the other pages, in the order they are written)
    std::vector<Cover> parts;
    Cover whole{};
};

// The blocks that fill a page between them, each once, made that page
void take_whole_pages(BlocksTaken &taken) {
    if (!all(taken.whole)) {
        return;
    }
    constexpr uint32_t ALL_BLOCKS = ~0u;
    std::array<uint32_t, kPages> filled{}; // (a bit for each of a page's blocks)
    std::bitset<kPages> by_blocks;         // (pages with a block in part, or twice: an upload wider than its buffer)
    for (const BlockTaken &t : taken.blocks) {
        const uint32_t page = t.block / kBlocksPerPage, block = 1u << (t.block % kBlocksPerPage);
        if (t.part != BlockTaken::whole || (filled[page] & block)) {
            by_blocks.set(page);
        }
        filled[page] |= block;
    }
    const auto is_whole = [&](uint32_t page) { return filled[page] == ALL_BLOCKS && !by_blocks[page]; };
    std::erase_if(taken.blocks, [&](const BlockTaken &t) { return is_whole(t.block / kBlocksPerPage); });
    for (uint32_t page = 0; page < kPages; page++) {
        if (is_whole(page)) {
            taken.pages.push_back(uint16_t(page));
        }
    }
}

BlocksTaken blocks_taken(const TransferRegs &regs, uint64_t pixels) {
    BlocksTaken out;
    out.whole.fill(uint64_t(word_parts(field(regs.bitbltbuf, 56, 6))) * 0x0101010101010101ull);
    for (const VramRect &r : upload_rects(regs, pixels)) {
        each_block(r, [&](uint32_t block, uint32_t x, uint32_t y) {
            const Cover cover = cover_in_block(r, x, y);
            BlockTaken taken;
            taken.block = uint16_t(block);
            if (cover != out.whole) {
                taken.part = uint16_t(out.parts.size());
                out.parts.push_back(cover);
            }
            out.blocks.push_back(taken);
            return true;
        });
    }
    take_whole_pages(out);
    return out;
}

// An upload, kept: its registers (the destination's fields only), its bytes (those its pixels take)
struct Chunk {
    TransferRegs regs;
    std::shared_ptr<const std::vector<uint8_t>> bytes; // (shared with the canvas's kept uploads: never changed)
    uint64_t pixels = 0;
    BlocksTaken taken; // (worked out once: the game sends most of its textures again every frame)
    uint64_t hash = 0;
    uint64_t seq = 0;           // the store's count when it was last uploaded
    uint64_t owner_entries = 0; // blocks' owner entries naming it (none: it owns nothing)
    std::optional<std::list<uint64_t>::iterator> unowned_at;
};

// One of a block's uploads, with the nibbles still its own
struct Owner {
    uint64_t chunk = 0;
    uint64_t seq = 0; // the store's count when it was written
    Cover cover{};
};

// Which uploads own each block of the GS's memory. Most of what the game sends fills whole pages (four blocks of five),
// the same textures every frame: such a page is held as one entry, and as its 32 blocks' only once a part of it is
// taken. An upload's entries count 32 for a page held whole, as its blocks' would.
class BlockOwners {
public:
    // A block's owners, oldest first
    std::span<const Owner> of(uint32_t block) const {
        const Owner &whole = pages_[block / kBlocksPerPage];
        return whole.chunk != no_chunk ? std::span<const Owner>(&whole, 1) : std::span<const Owner>(blocks_[block]);
    }
    // The owner of a page held whole (nullptr: its blocks have their own)
    const Owner *of_page(uint32_t page) const {
        return pages_[page].chunk != no_chunk ? &pages_[page] : nullptr;
    }
    // The owner's cover taken from those a block had, which keep the rest (lost(chunk, entries): the entries of theirs
    // that hold none any more). The entries the owner has more.
    template <class Lost> uint64_t take(uint32_t block, const Owner &owner, Lost &&lost) {
        split(block / kBlocksPerPage);
        std::vector<Owner> &owners = blocks_[block];
        // (the newest owner taking the same nibbles again, as an upload found again does: the older owners hold none
        // of them, so only its count moves)
        if (!owners.empty() && owners.back().chunk == owner.chunk && owners.back().cover == owner.cover) {
            owners.back().seq = owner.seq;
            return 0;
        }
        size_t kept = 0;
        for (Owner &o : owners) {
            for (size_t k = 0; k < o.cover.size(); k++) {
                o.cover[k] &= ~owner.cover[k];
            }
            if (any(o.cover)) {
                owners[kept++] = o;
            } else {
                lost(o.chunk, uint64_t(1));
            }
        }
        owners.resize(kept);
        owners.push_back(owner);
        return 1;
    }
    // A whole page taken (the owner's cover all of a block)
    template <class Lost> uint64_t take_page(uint32_t page, const Owner &owner, Lost &&lost) {
        Owner &whole = pages_[page];
        if (whole.chunk == owner.chunk) {
            whole.seq = owner.seq;
            return 0;
        }
        if (whole.chunk != no_chunk) {
            lost(whole.chunk, uint64_t(kBlocksPerPage));
        } else {
            for (uint32_t b = page * kBlocksPerPage; b < (page + 1) * kBlocksPerPage; b++) {
                for (const Owner &o : blocks_[b]) {
                    lost(o.chunk, uint64_t(1));
                }
                blocks_[b].clear();
            }
        }
        whole = owner;
        return kBlocksPerPage;
    }

private:
    static constexpr uint64_t no_chunk = 0; // (State::next_chunk begins at 1)
    // A page held whole held by its blocks from here
    void split(uint32_t page) {
        Owner &whole = pages_[page];
        if (whole.chunk == no_chunk) {
            return;
        }
        for (uint32_t b = page * kBlocksPerPage; b < (page + 1) * kBlocksPerPage; b++) {
            blocks_[b].assign(1, whole);
        }
        whole.chunk = no_chunk;
    }
    std::vector<std::vector<Owner>> blocks_ = std::vector<std::vector<Owner>>(kBlocks); // (none in a page held whole)
    std::vector<Owner> pages_ = std::vector<Owner>(kPages);
};

// Blocks of one page a walk read: the page, and a bit for each of its 32 blocks
struct PageBlocks {
    uint32_t page = 0;
    uint32_t blocks = 0;
};

void add_block(std::vector<PageBlocks> &read, uint32_t block) {
    uint32_t page = block / kBlocksPerPage, bit = 1u << (block % kBlocksPerPage);
    if (!read.empty() && read.back().page == page) {
        read.back().blocks |= bit; // (most blocks are the page of the block before)
        return;
    }
    for (PageBlocks &p : read) {
        if (p.page == page) {
            p.blocks |= bit;
            return;
        }
    }
    read.push_back({page, bit});
}

// The uploads a rectangle's nibbles are, in the order met, or where it is not the uploads'
struct Owners {
    TextureSource source = TextureSource::FromUploads;
    MissingBlock missing;
    std::vector<uint64_t> chunks;
};

// A texture's levels walked: their owners, and the blocks read to find them out
struct LevelsWalked {
    Owners owners;
    std::vector<PageBlocks> read;
};

// A resolve's answer kept: the walk's source, missing block and chunks (in the order met), the blocks it read and their
// pages' signatures then
struct KeptAnswer {
    TextureSource source = TextureSource::NotUploaded;
    MissingBlock missing;
    std::vector<uint64_t> chunks;
    std::vector<PageBlocks> read;
    std::vector<uint64_t> signatures; // (read's pages')
};

// The last answers to one question: the game sends one texture after another to the same place each frame, so what a
// texture there is read from goes round a few answers
struct KeptAnswers {
    static constexpr size_t MOST = 4;
    std::vector<KeptAnswer> last; // (MOST at most)
    size_t next = 0;              // (the one replaced next, once there are MOST)
};

// The destination's fields of a transfer: what makes two uploads of the same bytes the same
TransferRegs destination_of(const TransferRegs &regs) {
    return {regs.bitbltbuf & 0x3F3FFFFF00000000ull, regs.trxpos & 0x07FF07FF00000000ull,
            regs.trxreg & 0x00000FFF00000FFFull};
}

bool same_regs(const TransferRegs &a, const TransferRegs &b) {
    return a.bitbltbuf == b.bitbltbuf && a.trxpos == b.trxpos && a.trxreg == b.trxreg;
}

} // namespace

struct TextureStore::State {
    TextureStoreLimits limits;
    TextureStoreCounts counts;
    uint64_t seq = 0, next_chunk = 1, last_chunk = 0;
    uint64_t last_owned = 0; // (the seq of the newest owner)
    BlockOwners block_owners;
    // the count when a page was last drawn into or copied over, in its low 24 bits and in its top byte
    std::array<uint64_t, kPages> drawn_low_at{}, drawn_top_at{};
    // Native batches repeatedly draw the same colour/depth rectangles. Keep their address mapping, and when
    // their pages were marked: a mark says only that a draw came after an owner, so with no upload since, another draw
    // of the same rectangle changes nothing.
    struct DrawPages {
        bool valid = false;
        VramRect rect;
        std::bitset<kPages> pages;
        std::array<uint16_t, kPages> indices{};
        uint32_t count = 0;
        uint64_t marked_at = 0; // (the store's count when their marks were last written)
        bool matches(const VramRect &r) const {
            return valid && rect.bp == r.bp && rect.bw == r.bw && rect.psm == r.psm &&
                   rect.x == r.x && rect.y == r.y && rect.width_px == r.width_px && rect.height_px == r.height_px;
        }
    };
    std::array<DrawPages, 2> draw_pages;
    uint32_t next_draw_pages = 0;
    // a stretch's watch of its reads: the blocks written in it (the CLUT buffer last), and the reads noted so far
    // (mutable: a read notes itself from the const methods too)
    mutable bool watching = false;
    mutable std::array<uint32_t, kPages + 1> written_in_stretch{}; // (a bit a block; kPages: the CLUT buffer)
    mutable PagesRead read_now;
    // each page's signature as last made (512 the CLUT buffer), and the pages changed since (made again when asked)
    mutable std::array<uint64_t, kPages + 1> signatures{};
    mutable std::bitset<kPages + 1> signature_stale = std::bitset<kPages + 1>().set();
    // resolve's answers kept, by what was asked (the key without its chunks)
    std::unordered_map<TextureKey, KeptAnswers, KeyHash> answers;
    std::unordered_map<uint64_t, Chunk> chunks;
    std::unordered_multimap<uint64_t, uint64_t> chunk_by_hash;
    std::unordered_map<uint64_t, uint64_t> chunk_by_regs; // the chunk last kept or found by a hash of its registers
    // (upload_known) by known block, where it was last uploaded and the chunk it was kept as
    struct KnownChunk {
        TransferRegs dest;
        uint64_t chunk = 0;
    };
    std::unordered_map<uint32_t, KnownChunk> known;
    std::list<uint64_t> unowned; // (chunks owning nothing, oldest first)
    size_t unowned_bytes = 0, chunk_bytes = 0;
    std::vector<uint8_t> scratch = std::vector<uint8_t>(GSN_VRAM_BYTES); // the VRAM a texture is decoded in
    // decoded textures, most recently used first
    using Decoded = std::pair<TextureKey, std::shared_ptr<const DecodedTexture>>;
    std::list<Decoded> decoded;
    std::unordered_map<TextureKey, std::list<Decoded>::iterator, KeyHash> decoded_by_key;
    size_t decoded_bytes = 0;
    // the CLUT buffer mirrored: its 512 halfwords, those not loaded from uploads, the CLD's CBP0/CBP1
    std::array<uint16_t, 512> clut{};
    std::array<bool, 512> clut_unloaded = [] {
        std::array<bool, 512> all{};
        all.fill(true);
        return all;
    }();
    // counts the mirror's changes (clut, clut_unloaded); clut_colours' last answer, kept with what it was for
    uint64_t clut_version = 1;
    mutable uint64_t clut_kept_version = 0, clut_kept_tex0 = 0, clut_kept_texa = 0;
    mutable ClutColours clut_kept;
    std::array<uint32_t, 2> clut_cbp = {UINT32_MAX, UINT32_MAX};
    // a CLUT load's entries decoded, and the colours last made of them, for the TEXA they were made with (0 if it has no
    // part in them)
    struct ClutDecoded {
        std::array<uint32_t, 256> values{};
        std::optional<ClutColours> colours;
        uint64_t colours_texa = 0;
    };
    std::unordered_map<std::vector<uint64_t>, ClutDecoded, WordsHash> clut_decoded;
    // What the last load from uploads left in the mirror: its entries (one of clut_decoded; nullptr when something else
    // wrote the mirror since) and where they are
    struct ClutLoaded {
        ClutDecoded *decoded = nullptr;
        uint32_t first = 0, entries = 0;
        bool ct32 = false;
        bool holds(uint32_t at, uint32_t count, bool of_ct32) const {
            return decoded && first == at && entries == count && ct32 == of_ct32;
        }
    };
    ClutLoaded clut_loaded;
    // local copies from uploads made (TextureStore::copied): their registers and source chunks, the chunk they made
    std::unordered_map<std::vector<uint64_t>, uint64_t, WordsHash> copies_made;

    uint64_t keep(const TransferRegs &regs, std::span<const uint8_t> bytes, uint64_t pixels);
    void own(uint64_t id);
    bool upload_chunk_again(uint64_t chunk);
    // The entries the owners before an upload lose to it. An upload mostly covers one other's (a place of the GS's
    // memory the game sends its textures to in turn), so the last loser is not looked up again for each.
    struct Losers {
        uint64_t id = 0;
        Chunk *chunk = nullptr; // (id's; chunks are let go only after an upload's blocks are all taken)
        std::vector<uint64_t> now_unowned;
    };
    bool drawn_over(uint32_t page, uint64_t seq, uint8_t parts) const;
    uint64_t signature_of(uint32_t page) const;
    uint64_t make_signature(uint32_t page) const;
    void changed(uint32_t page);
    const KeptAnswer *kept_answer(const TextureKey &asked) const;
    LevelsWalked walk_levels(const TextureKey &asked) const;
    void keep_answer(const TextureKey &asked, const LevelsWalked &walked);
    void note_read(uint32_t block) const;
    void note_reads(const std::vector<PageBlocks> &read) const;
    void note_write(uint32_t block);
    void load_mirror(uint32_t first, std::span<const uint16_t> values);
    void unload_mirror(uint32_t first, uint32_t count);
    void lose_entries(uint64_t id, uint64_t entries, Losers &losers);
    void note_page_replaced(uint32_t page);
    void mark_unowned(uint64_t id);
    void mark_owned(Chunk &c);
    void let_go_unowned();
    Owners owners_of(const VramRect &r, uint32_t level) const;
    template <class OnBlock> Owners owners_walk(const VramRect &r, uint32_t level, OnBlock &&on_block) const;
    void write_chunk(const Chunk &c);
    void write_chunk_in(const Chunk &c, const std::bitset<kBlocks> &wanted);
    void write_chunks(const std::vector<uint64_t> &ids);
    void write_chunks_for(const std::vector<uint64_t> &ids, std::span<const VramRect> read);
    bool copied_from_uploads(const TextureKey &key, DecodedTexture &t) const;
    bool read_from_blocks_sent(const TextureKey &key, DecodedTexture &t) const;
    std::optional<std::vector<uint8_t>> copied_as_sent(const VramRect &from, const VramRect &to, uint64_t chunk) const;
    std::shared_ptr<const DecodedTexture> decode(const TextureKey &key);
    void keep_decoded(const TextureKey &key, std::shared_ptr<const DecodedTexture> texture);
    ClutDecoded &clut_from(const std::vector<uint64_t> &ids, uint64_t tex0, uint64_t texclut);
    void sort_by_upload(std::vector<uint64_t> &ids) const;
};

// The chunk an upload is: found again (the same bytes to the same place), or kept new
uint64_t TextureStore::State::keep(const TransferRegs &regs, std::span<const uint8_t> bytes, uint64_t pixels) {
    // (most uploads are the last one to the same place again, the game's textures sent each frame: that chunk is
    // compared first, without hashing; there is at most one chunk of the same registers and bytes)
    const uint64_t at = mix(mix(mix(0, regs.bitbltbuf), regs.trxpos), regs.trxreg);
    auto last = chunk_by_regs.find(at);
    if (last != chunk_by_regs.end()) {
        auto c = chunks.find(last->second);
        if (c != chunks.end() && same_regs(c->second.regs, regs) &&
            std::equal(c->second.bytes->begin(), c->second.bytes->end(), bytes.begin(), bytes.end())) {
            return last->second;
        }
    }
    if (chunk_by_regs.size() >= 65536) {
        chunk_by_regs.clear();
    }
    uint64_t hash = hash_bytes(at, bytes);
    auto range = chunk_by_hash.equal_range(hash);
    for (auto it = range.first; it != range.second; ++it) {
        const Chunk &c = chunks.at(it->second);
        if (same_regs(c.regs, regs) && std::equal(c.bytes->begin(), c.bytes->end(), bytes.begin(), bytes.end())) {
            chunk_by_regs[at] = it->second;
            return it->second;
        }
    }
    uint64_t id = next_chunk++;
    chunk_by_regs[at] = id;
    Chunk &c = chunks[id];
    c.regs = regs;
    auto copy = std::make_shared<std::vector<uint8_t>>(bytes.size());
    memcpy(copy->data(), bytes.data(), bytes.size()); // (libc++ copies a range a byte at a time)
    c.bytes = std::move(copy);
    c.pixels = pixels;
    c.taken = blocks_taken(regs, pixels);
    c.hash = hash;
    chunk_by_hash.emplace(hash, id);
    chunk_bytes += bytes.size();
    counts.chunks_new++;
    return id;
}

// The chunk's nibbles are its own: taken from the uploads before it, which keep the rest
void TextureStore::State::own(uint64_t id) {
    Chunk &c = chunks.at(id);
    c.seq = last_owned = ++seq;
    Losers losers;
    const auto lost = [&](uint64_t loser, uint64_t entries) { lose_entries(loser, entries, losers); };
    // (the owners a block has before this upload decide what it answers after, so they are read first; a block with
    // none is answered by this upload alone)
    for (uint32_t page : c.taken.pages) {
        note_page_replaced(page);
        changed(page);
        c.owner_entries += block_owners.take_page(page, {id, c.seq, c.taken.whole}, lost);
    }
    for (const BlockTaken &t : c.taken.blocks) {
        if (!block_owners.of(t.block).empty()) {
            note_read(t.block);
        }
        note_write(t.block);
        changed(t.block / kBlocksPerPage);
        const Cover &cover = t.part == BlockTaken::whole ? c.taken.whole : c.taken.parts[t.part];
        c.owner_entries += block_owners.take(t.block, {id, c.seq, cover}, lost);
    }
    if (c.owner_entries > 0) {
        mark_owned(c);
    }
    for (uint64_t lost : losers.now_unowned) {
        mark_unowned(lost);
    }
    let_go_unowned();
}

// Whether a draw over a page (the parts of it: low 24 bits, top byte) came after an owner's seq
bool TextureStore::State::drawn_over(uint32_t page, uint64_t seq, uint8_t parts) const {
    return ((parts & kLowParts) && drawn_low_at[page] > seq) || ((parts & kTopParts) && drawn_top_at[page] > seq);
}

// A page's signature, as kept: made again only when the page changed since it was last made
uint64_t TextureStore::State::signature_of(uint32_t page) const {
    if (signature_stale[page]) {
        signatures[page] = make_signature(page);
        signature_stale.reset(page);
    }
    return signatures[page];
}

// Something in the page (512 the CLUT buffer) changed: its signature is made again when next asked
void TextureStore::State::changed(uint32_t page) {
    signature_stale.set(page);
}

// A page's signature: a hash of what the store answers from it, the same for two pages that answer the same. Per block
// (32 in a page, in order): the owners, each as its chunk, its cover, and whether its low parts and its top parts are
// drawn over (yes or no, never the seq: an upload again of an owner leaves it as it was). The owners are added up, so
// their order does not count. Then whether the page was ever drawn into, low parts and top byte apart (a block no upload
// owns answers DrawnSurface or NotUploaded by it). The CLUT buffer (page 512) hashes its mirror: entries, loaded marks,
// CBPs.
uint64_t TextureStore::State::make_signature(uint32_t page) const {
    uint64_t h = 0;
    if (page == kClutPage) {
        for (size_t i = 0; i < clut.size(); i++) {
            h = mix(mix(h, clut[i]), clut_unloaded[i]);
        }
        return mix(mix(h, clut_cbp[0]), clut_cbp[1]);
    }
    const uint64_t ever_drawn = uint64_t(drawn_low_at[page] != 0) | uint64_t(drawn_top_at[page] != 0) << 1;
    if (const Owner *whole = block_owners.of_page(page)) {
        h = mix(mix(h, 0x9A6E0F11ull), whole->chunk); // (one upload's: its cover is all of each block)
        h = mix(h, uint64_t(drawn_over(page, whole->seq, kLowParts)) | uint64_t(drawn_over(page, whole->seq, kTopParts)) << 1);
        return mix(h, ever_drawn);
    }
    for (uint32_t b = page * kBlocksPerPage; b < (page + 1) * kBlocksPerPage; b++) {
        const std::span<const Owner> owners = block_owners.of(b);
        if (owners.empty()) {
            h = mix(h, 0x0E3791E5ull); // (an empty block)
            continue;
        }
        uint64_t sum = 0;
        for (const Owner &o : owners) {
            uint8_t parts = word_parts_in(o.cover);
            uint64_t oh = mix(0, o.chunk);
            for (uint64_t word : o.cover) {
                oh = mix(oh, word);
            }
            oh = mix(oh, drawn_over(page, o.seq, parts & kLowParts) ? 1 : 0);
            sum += mix(oh, drawn_over(page, o.seq, parts & kTopParts) ? 1 : 0);
        }
        h = mix(mix(h, sum), owners.size());
    }
    return mix(h, ever_drawn);
}

// The answer kept for this question, if every page its walk read answers as it did then (nullptr: walk)
const KeptAnswer *TextureStore::State::kept_answer(const TextureKey &asked) const {
    auto found = answers.find(asked);
    if (found == answers.end()) {
        return nullptr;
    }
    const auto holds = [this](const KeptAnswer &kept) {
        for (size_t i = 0; i < kept.read.size(); i++) {
            if (signature_of(kept.read[i].page) != kept.signatures[i]) {
                return false;
            }
        }
        return true;
    };
    const std::vector<KeptAnswer> &last = found->second.last;
    const auto kept = std::find_if(last.begin(), last.end(), holds);
    return kept != last.end() ? &*kept : nullptr;
}

// A walk's answer kept for its question (all let go first when the limit is met)
void TextureStore::State::keep_answer(const TextureKey &asked, const LevelsWalked &walked) {
    if (limits.answers_kept == 0) {
        return;
    }
    if (answers.size() >= limits.answers_kept) {
        answers.clear();
    }
    KeptAnswers &all = answers[asked];
    if (all.last.size() < KeptAnswers::MOST) {
        all.last.emplace_back();
        all.next = all.last.size() - 1;
    }
    KeptAnswer &kept = all.last[all.next];
    all.next = (all.next + 1) % KeptAnswers::MOST;
    kept.source = walked.owners.source;
    kept.missing = walked.owners.missing;
    kept.chunks = walked.owners.chunks;
    kept.read = walked.read;
    kept.signatures.clear();
    for (const PageBlocks &p : walked.read) {
        kept.signatures.push_back(signature_of(p.page));
    }
}

// A block read: while a stretch is watched, a block not written in it reads its page, with the page's signature now
// (unless read already in it)
void TextureStore::State::note_read(uint32_t block) const {
    const uint32_t page = block / kBlocksPerPage; // (kClutBlock's is kClutPage)
    if (!watching || (written_in_stretch[page] >> (block % kBlocksPerPage) & 1u)) {
        return;
    }
    if (read_now.pages[page]) {
        return;
    }
    read_now.pages.set(page);
    read_now.signatures[page] = signature_of(page);
}

// A kept answer's blocks read again, as its walk read them
void TextureStore::State::note_reads(const std::vector<PageBlocks> &read) const {
    for (const PageBlocks &p : read) {
        for (uint32_t b = 0; b < kBlocksPerPage; b++) {
            if (p.blocks & (1u << b)) {
                note_read(p.page * kBlocksPerPage + b);
            }
        }
    }
}

void TextureStore::State::note_write(uint32_t block) {
    written_in_stretch[block / kBlocksPerPage] |= 1u << (block % kBlocksPerPage);
}

// A page's blocks all about to be another upload's: those with an owner read, and all of them written
void TextureStore::State::note_page_replaced(uint32_t page) {
    for (uint32_t b = page * kBlocksPerPage; watching && b < (page + 1) * kBlocksPerPage; b++) {
        if (!block_owners.of(b).empty()) {
            note_read(b);
        }
    }
    written_in_stretch[page] = ~0u;
}

// (the caller marks the CLUT page changed)
// The mirror's halfwords from first on loaded from uploads
void TextureStore::State::load_mirror(uint32_t first, std::span<const uint16_t> values) {
    const auto mine = clut.begin() + first;
    const auto marks = clut_unloaded.begin() + first;
    const auto marks_end = marks + std::ptrdiff_t(values.size());
    if (std::equal(values.begin(), values.end(), mine) && std::find(marks, marks_end, true) == marks_end) {
        return;
    }
    clut_version++;
    std::copy(values.begin(), values.end(), mine);
    std::fill(marks, marks_end, false);
}

// The mirror's halfwords from first on loaded, but not from uploads: marked, their values kept
void TextureStore::State::unload_mirror(uint32_t first, uint32_t count) {
    for (uint32_t at = first; at < first + count; at++) {
        clut_version += clut_unloaded[at] ? 0 : 1;
        clut_unloaded[at] = true;
    }
}

void TextureStore::State::lose_entries(uint64_t id, uint64_t entries, Losers &losers) {
    if (!losers.chunk || losers.id != id) {
        losers.id = id;
        losers.chunk = &chunks.at(id);
    }
    losers.chunk->owner_entries -= entries;
    if (losers.chunk->owner_entries == 0) {
        losers.now_unowned.push_back(id);
    }
}

// A chunk that owns nothing (any more): kept, to be found again, while those like it fit the limit
void TextureStore::State::mark_unowned(uint64_t id) {
    Chunk &c = chunks.at(id);
    if (c.owner_entries > 0 || c.unowned_at) {
        return;
    }
    c.unowned_at = unowned.insert(unowned.end(), id);
    unowned_bytes += c.bytes->size();
}

void TextureStore::State::mark_owned(Chunk &c) {
    if (!c.unowned_at) {
        return;
    }
    unowned.erase(*c.unowned_at);
    c.unowned_at.reset();
    unowned_bytes -= c.bytes->size();
}

// The oldest chunks that own nothing let go beyond the limit (no block names them)
void TextureStore::State::let_go_unowned() {
    while (unowned_bytes > limits.unowned_chunk_bytes && !unowned.empty()) {
        uint64_t id = unowned.front();
        unowned.pop_front();
        const Chunk &c = chunks.at(id);
        unowned_bytes -= c.bytes->size();
        chunk_bytes -= c.bytes->size();
        auto range = chunk_by_hash.equal_range(c.hash);
        for (auto it = range.first; it != range.second; ++it) {
            if (it->second == id) {
                chunk_by_hash.erase(it);
                break;
            }
        }
        chunks.erase(id);
    }
}

// The uploads a wrapped rectangle's nibbles are: every nibble an upload's, and that upload's page not drawn
// into or copied over since in that nibble
Owners TextureStore::State::owners_of(const VramRect &r, uint32_t level) const {
    return owners_walk(r, level, [](uint32_t) {});
}

// owners_of's walk, on_block(block) told of each block read
template <class OnBlock>
Owners TextureStore::State::owners_walk(const VramRect &r, uint32_t level, OnBlock &&on_block) const {
    Owners found;
    each_block(r, [&](uint32_t block, uint32_t x, uint32_t y) {
        Cover need = cover_in_block(r, x, y);
        uint32_t page = block / kBlocksPerPage;
        note_read(block);
        on_block(block);
        Cover covered{};
        for (const Owner &o : block_owners.of(block)) {
            Cover theirs = both(o.cover, need);
            if (!any(theirs)) {
                continue;
            }
            uint8_t parts = word_parts_in(theirs);
            if (drawn_over(page, o.seq, parts)) {
                found.source = TextureSource::DrawnSurface;
                found.missing = {level, block};
                return false;
            }
            if (std::find(found.chunks.begin(), found.chunks.end(), o.chunk) == found.chunks.end()) {
                found.chunks.push_back(o.chunk);
            }
            for (size_t k = 0; k < covered.size(); k++) {
                covered[k] |= theirs[k];
            }
        }
        if (covered != need) {
            uint8_t parts = word_parts_in(need);
            bool drawn = ((parts & kLowParts) && drawn_low_at[page]) || ((parts & kTopParts) && drawn_top_at[page]);
            found.source = drawn ? TextureSource::DrawnSurface : TextureSource::NotUploaded;
            found.missing = {level, block};
            return false;
        }
        return true;
    });
    return found;
}

// A texture's levels walked (the key's shape, places and part read): the uploads every level read is, in the order met,
// or the first level that is not the uploads'; the blocks read in all
LevelsWalked TextureStore::State::walk_levels(const TextureKey &asked) const {
    LevelsWalked all;
    for (uint32_t l = 0; l < asked.levels; l++) {
        VramRect r = wrapped({asked.level_tbp[l], asked.level_tbw[l], asked.psm, 0, 0, std::max(1u, asked.read_cols >> l),
                              std::max(1u, asked.read_rows >> l)});
        Owners owners = owners_walk(r, l, [&](uint32_t block) { add_block(all.read, block); });
        if (owners.source != TextureSource::FromUploads) {
            all.owners.source = owners.source;
            all.owners.missing = owners.missing;
            all.owners.chunks.clear();
            return all;
        }
        for (uint64_t id : owners.chunks) {
            if (std::find(all.owners.chunks.begin(), all.owners.chunks.end(), id) == all.owners.chunks.end()) {
                all.owners.chunks.push_back(id);
            }
        }
    }
    return all;
}

// Oldest first: the order they were last uploaded in
void TextureStore::State::sort_by_upload(std::vector<uint64_t> &ids) const {
    std::sort(ids.begin(), ids.end(), [&](uint64_t a, uint64_t b) { return chunks.at(a).seq < chunks.at(b).seq; });
}

// The chunks (oldest first) written into the scratch VRAM's blocks the rectangles read, those made zero first: the
// other blocks are left as they are
void TextureStore::State::write_chunks_for(const std::vector<uint64_t> &ids, std::span<const VramRect> read) {
    std::bitset<kBlocks> wanted;
    for (const VramRect &r : read) {
        each_block(r, [&](uint32_t block, uint32_t, uint32_t) {
            memset(scratch.data() + size_t(block) * 256, 0, 256);
            wanted.set(block);
            return true;
        });
    }
    for (uint64_t id : ids) {
        write_chunk_in(chunks.at(id), wanted);
    }
}

// The chunk's pixels in the wanted blocks written into the scratch VRAM: blocks beside each other as one, a row at a
// time
void TextureStore::State::write_chunk_in(const Chunk &c, const std::bitset<kBlocks> &wanted) {
    const VramRect sent = sent_to(c.regs);
    if (sent.width_px > kWrap || sent.height_px > kWrap) { // (its last rows run over its first)
        write_chunk(c);
        return;
    }
    GsnUpload u;
    gsn_upload_begin(&u, c.regs.bitbltbuf, c.regs.trxpos, c.regs.trxreg);
    for (const VramRect &r : upload_rects(c.regs, c.pixels)) {
        const uint32_t block_w = block_width_px(r.psm), block_h = block_height_px(r.psm);
        uint32_t left = 0, right = 0, top = 0; // (the blocks met and not written yet: none when left == right)
        auto write_run = [&] {
            const uint32_t x0 = std::max(left, r.x), x1 = std::min(right, r.x + r.width_px);
            const uint32_t y1 = std::min(top + block_h, r.y + r.height_px);
            for (uint32_t y = std::max(top, r.y); x0 < x1 && y < y1; y++) {
                // (the row the upload ended in can be past the wrap, its corner wrapped with it: the row sent is not)
                const uint32_t row = (y + kWrap - sent.y) % kWrap;
                gsn_upload_run(scratch.data(), &u, c.bytes->data(), x0 - sent.x, row, x1 - x0);
            }
            left = right = 0;
        };
        each_block(r, [&](uint32_t block, uint32_t x, uint32_t y) {
            if (!wanted[block]) {
                return true;
            }
            if (left == right || y != top || x != right) {
                write_run();
                left = x;
                top = y;
            }
            right = x + block_w;
            return true;
        });
        write_run();
    }
}

// The chunk written into the scratch VRAM, all of it
void TextureStore::State::write_chunk(const Chunk &c) {
    GsnUpload u;
    gsn_upload_begin(&u, c.regs.bitbltbuf, c.regs.trxpos, c.regs.trxreg);
    gsn_upload_data(&u, scratch.data(), c.bytes->data(), c.bytes->size(), nullptr, nullptr);
}

// The chunks (oldest first) written into the scratch VRAM
void TextureStore::State::write_chunks(const std::vector<uint64_t> &ids) {
    for (uint64_t id : ids) {
        write_chunk(chunks.at(id));
    }
}

// Whether a rectangle's pixels are each at an address of their own, those of the buffer's pixels (x, y): inside its
// buffer's width (a buffer under a page wide: inside its one page) and before the end of VRAM
bool lies_flat(const VramRect &r) {
    const uint32_t page_w = page_width_px(r.psm), page_h = page_height_px(r.psm);
    const uint32_t pages_across = r.bw * 64 / page_w, right = r.x + r.width_px, bottom = r.y + r.height_px;
    if (right > kWrap || bottom > kWrap || right > std::max(pages_across, 1u) * page_w ||
        (pages_across == 0 && bottom > page_h)) {
        return false;
    }
    const uint32_t pages = (bottom + page_h - 1) / page_h * std::max(pages_across, 1u);
    return r.bp + pages * 32 <= 16384;
}

// An upload's pixel number at, as gsn_vram_read_row gives it back in the format it was sent in
uint32_t sent_pixel(const uint8_t *bytes, int pixel_bits, size_t at) {
    switch (pixel_bits) {
    case 4: return (bytes[at / 2] >> (at % 2 * 4)) & 0xF;
    case 8: return bytes[at];
    case 16: return uint32_t(bytes[at * 2]) | uint32_t(bytes[at * 2 + 1]) << 8;
    case 24: return uint32_t(bytes[at * 3]) | uint32_t(bytes[at * 3 + 1]) << 8 | uint32_t(bytes[at * 3 + 2]) << 16;
    default: {
        uint32_t v;
        memcpy(&v, bytes + at * 4, 4);
        return v;
    }
    }
}

// A texture of one level whose uploads were sent to its own buffer in its own format: their pixels are its texels, laid
// out in rows already, and are copied to their places with no VRAM between. False, t untouched, when an upload is
// anything else (its bytes are then read as the GS would, through VRAM). The part of the texture read is filled.
bool TextureStore::State::copied_from_uploads(const TextureKey &key, DecodedTexture &t) const {
    // (a texture is as wide as a power of two, its buffer as its picture: past the buffer's width the GS reads on in
    // the next row of pages, so those columns are its first ones, a page's height further down)
    const uint32_t cols = std::min(key.read_cols, std::max(key.level_tbw[0] * 64, page_width_px(key.psm)));
    const uint32_t past = key.read_cols - cols;
    const uint32_t rows = key.read_rows + (past > 0 ? page_height_px(key.psm) : 0);
    const VramRect read = {key.level_tbp[0], key.level_tbw[0], key.psm, 0, 0, cols, rows};
    if (key.levels != 1 || past > cols || rows > t.height_px || !lies_flat(read)) {
        return false;
    }
    for (uint64_t id : key.chunks) {
        const Chunk &c = chunks.at(id);
        const VramRect to = sent_to(c.regs);
        const bool all_sent = c.pixels == uint64_t(to.width_px) * to.height_px;
        if (to.bp != read.bp || to.bw != read.bw || to.psm != read.psm || !all_sent || !lies_flat(to)) {
            return false;
        }
    }
    const int pixel_bits = gsn_psm_bits(key.psm);
    for (uint64_t id : key.chunks) {
        const Chunk &c = chunks.at(id);
        const uint8_t *bytes = c.bytes->data();
        const VramRect to = sent_to(c.regs);
        const uint32_t across = to.x < cols ? std::min(to.width_px, cols - to.x) : 0;
        const uint32_t down = to.y < rows ? std::min(to.height_px, rows - to.y) : 0;
        for (uint32_t y = 0; y < down; y++) {
            const size_t from = size_t(y) * to.width_px, at = size_t(to.y + y) * t.width_px + to.x;
            if (pixel_bits == 32) {
                memcpy(t.rgba.data() + at, bytes + from * 4, size_t(across) * 4);
            } else if (pixel_bits == 8) {
                memcpy(t.indices.data() + at, bytes + from, across);
            } else if (t.kind == TexelKind::Index8) {
                for (uint32_t x = 0; x < across; x++) {
                    t.indices[at + x] = uint8_t(sent_pixel(bytes, pixel_bits, from + x));
                }
            } else {
                for (uint32_t x = 0; x < across; x++) {
                    t.rgba[at + x] = rgba_of(key.psm, sent_pixel(bytes, pixel_bits, from + x));
                }
            }
        }
    }
    for (uint32_t y = 0; past > 0 && y < key.read_rows; y++) {
        const size_t to = size_t(y) * t.width_px + cols;
        const size_t from = size_t(y + page_height_px(key.psm)) * t.width_px;
        if (t.kind == TexelKind::Index8) {
            memcpy(t.indices.data() + to, t.indices.data() + from, past);
        } else {
            memcpy(t.rgba.data() + to, t.rgba.data() + from, size_t(past) * 4);
        }
    }
    return true;
}

// How a 256-byte block of the GS's memory written as PSMCT32 is read as another format: for each texel of the block, a
// row after another, the byte of the block's 8 x 8 pixels as they were sent (a row after another, 4 bytes each) that
// holds it, and for 4 bits which half
struct BlockReadAs {
    static constexpr uint32_t SENT_SIDE = 8, MOST_TEXELS = 512;
    uint32_t width = 0, height = 0; // (a block of the format, in texels)
    uint8_t mask = 0;               // (a texel's bits, of its byte shifted)
    std::array<uint8_t, MOST_TEXELS> byte{}, shift{};

    explicit BlockReadAs(uint32_t psm)
        : width(block_width_px(psm)), height(block_height_px(psm)), mask(gsn_psm_bits(psm) == 4 ? 0xF : 0xFF) {
        std::array<uint8_t, 64> sent_at{}; // (the pixel at each word of the block)
        for (uint32_t i = 0; i < 64; i++) {
            sent_at[gsn_vram_offset(GSN_PSMCT32, 0, 1, i % SENT_SIDE, i / SENT_SIDE, nullptr) / 4] = uint8_t(i);
        }
        for (uint32_t i = 0; i < width * height; i++) {
            int nibble = -1;
            const uint32_t at = gsn_vram_offset(psm, 0, 2, i % width, i / width, &nibble);
            byte[i] = uint8_t(sent_at[at / 4] * 4 + at % 4);
            shift[i] = nibble > 0 ? 4 : 0;
        }
    }
    // (nullptr: a format no texture sent so has)
    static const BlockReadAs *of(uint32_t psm) {
        static const BlockReadAs as_ct32(GSN_PSMCT32), as_t8(GSN_PSMT8), as_t4(GSN_PSMT4);
        return psm == GSN_PSMCT32 ? &as_ct32 : psm == GSN_PSMT8 ? &as_t8 : psm == GSN_PSMT4 ? &as_t4 : nullptr;
    }
};

// Where in a page of PSMCT32 (8 blocks across, 4 down) each of its 32 blocks is
struct BlockPlace {
    uint8_t across = 0, down = 0;
};
std::array<BlockPlace, kBlocksPerPage> ct32_block_places() {
    std::array<BlockPlace, kBlocksPerPage> places{};
    for (uint32_t i = 0; i < kBlocksPerPage; i++) {
        const uint32_t across = i % 8, down = i / 8;
        places[gsn_vram_offset(GSN_PSMCT32, 0, 1, across * 8, down * 8, nullptr) / 256] = {uint8_t(across), uint8_t(down)};
    }
    return places;
}

// The bytes of the pixel an upload of whole PSMCT32 blocks sent first of a block of the GS's memory (nullptr: not in
// it). A block's place is gsn_vram_offset's the other way: its page, and its place in the page
const uint8_t *sent_block(const VramRect &sent, const uint8_t *bytes, uint32_t block) {
    static const std::array<BlockPlace, kBlocksPerPage> places = ct32_block_places();
    if (block < sent.bp) {
        return nullptr;
    }
    const uint32_t page = (block - sent.bp) / kBlocksPerPage;
    const BlockPlace place = places[(block - sent.bp) % kBlocksPerPage];
    const uint32_t x = page % sent.bw * 64 + place.across * 8u, y = page / sent.bw * 32 + place.down * 8u;
    if (x < sent.x || y < sent.y || x >= sent.x + sent.width_px || y >= sent.y + sent.height_px) {
        return nullptr;
    }
    return bytes + (size_t(y - sent.y) * sent.width_px + (x - sent.x)) * 4;
}

// Where a block's texels go in a texture's (all its levels'): the first's place, a row's length, and how many of the
// block are the texture's
struct TexelsTo {
    size_t at = 0;
    uint32_t stride = 0, across = 0, down = 0;
};

// A block's texels, from its pixels as sent (sent_block's; row_bytes: from a row of them to the next)
void read_block(const BlockReadAs &as, const uint8_t *sent, size_t row_bytes, const TexelsTo &to, DecodedTexture &t) {
    constexpr size_t SENT_ROW = BlockReadAs::SENT_SIDE * 4;
    const uint8_t mask = as.mask;
    std::array<uint8_t, 256> pixels;
    for (size_t row = 0; row < BlockReadAs::SENT_SIDE; row++) {
        memcpy(pixels.data() + row * SENT_ROW, sent + row * row_bytes, SENT_ROW);
    }
    for (size_t row = 0; row < to.down; row++) {
        const size_t at = to.at + row * to.stride;
        if (t.kind == TexelKind::Rgba8) { // (PSMCT32: as sent)
            memcpy(t.rgba.data() + at, pixels.data() + row * SENT_ROW, size_t(to.across) * 4);
            continue;
        }
        const uint8_t *const byte = as.byte.data() + row * as.width, *const shift = as.shift.data() + row * as.width;
        uint8_t *const out = t.indices.data() + at;
        for (uint32_t i = 0; i < to.across; i++) {
            out[i] = uint8_t(pixels[byte[i]] >> shift[i]) & mask;
        }
    }
}

// A texture all of one upload sent as PSMCT32, as the game sends most: many textures at once, as the GS's memory is to
// hold them, read by their own formats at their own places in it. What the GS would shuffle twice (an upload's pixels
// into its blocks, a texture's out of them) is once here, by a table, with no VRAM between. False when the texture is
// anything else: t is then to be written whole.
bool TextureStore::State::read_from_blocks_sent(const TextureKey &key, DecodedTexture &t) const {
    const BlockReadAs *as = BlockReadAs::of(key.psm);
    if (!as || key.chunks.size() != 1) {
        return false;
    }
    const Chunk &c = chunks.at(key.chunks[0]);
    const VramRect sent = sent_to(c.regs);
    const bool whole_blocks = (sent.x | sent.y | sent.width_px | sent.height_px) % BlockReadAs::SENT_SIDE == 0;
    if (sent.psm != GSN_PSMCT32 || sent.bw == 0 || !whole_blocks || !lies_flat(sent) ||
        c.pixels != uint64_t(sent.width_px) * sent.height_px) {
        return false;
    }
    bool all_sent = true;
    for (uint32_t l = 0; l < key.levels && all_sent; l++) {
        const uint32_t cols = std::max(1u, key.read_cols >> l), rows = std::max(1u, key.read_rows >> l);
        const uint32_t stride = t.level_width(l);
        each_block(wrapped({key.level_tbp[l], key.level_tbw[l], key.psm, 0, 0, cols, rows}),
                   [&](uint32_t block, uint32_t x, uint32_t y) {
                       const uint8_t *from = sent_block(sent, c.bytes->data(), block);
                       if (!from) {
                           all_sent = false;
                           return false;
                       }
                       const TexelsTo to = {t.level_start[l] + size_t(y) * stride + x, stride,
                                            std::min(as->width, cols - x), std::min(as->height, rows - y)};
                       read_block(*as, from, size_t(sent.width_px) * 4, to, t);
                       return true;
                   });
    }
    return all_sent;
}

// The pixels a copy writes, all of them one upload's: its bytes from as they were sent, a row at a time, with no VRAM
// between (the game scrolls a texture so, its rows copied round a line further each frame). None where the upload's rows
// are not from's (another buffer or format, a part not sent, rows not of whole bytes) or the copy may write over what
// it reads.
std::optional<std::vector<uint8_t>> TextureStore::State::copied_as_sent(const VramRect &from, const VramRect &to,
                                                                        uint64_t chunk) const {
    const Chunk &c = chunks.at(chunk);
    const VramRect sent = sent_to(c.regs);
    const bool all_sent = c.pixels == uint64_t(sent.width_px) * sent.height_px;
    if (from.psm != to.psm || sent.psm != from.psm || sent.bp != from.bp || sent.bw != from.bw || !all_sent ||
        !lies_flat(sent) || !lies_flat(from) || !lies_flat(to) || (pages_of(from) & pages_of(to)).any()) {
        return std::nullopt;
    }
    if (from.x < sent.x || from.y < sent.y || from.x + from.width_px > sent.x + sent.width_px ||
        from.y + from.height_px > sent.y + sent.height_px) {
        return std::nullopt;
    }
    const size_t pixel_bits = size_t(gsn_psm_bits(from.psm));
    const size_t row_bits = from.width_px * pixel_bits, sent_row_bits = sent.width_px * pixel_bits;
    const size_t left_bits = (from.x - sent.x) * pixel_bits;
    if (row_bits % 8 != 0 || sent_row_bits % 8 != 0 || left_bits % 8 != 0) {
        return std::nullopt;
    }
    const size_t row_bytes = row_bits / 8, sent_row_bytes = sent_row_bits / 8;
    std::vector<uint8_t> bytes(row_bytes * from.height_px);
    for (uint32_t y = 0; y < from.height_px; y++) {
        memcpy(bytes.data() + y * row_bytes, c.bytes->data() + (from.y - sent.y + y) * sent_row_bytes + left_bits / 8,
               row_bytes);
    }
    return bytes;
}

// A texture's levels from its chunks: copied when they are its texels as they stand, else written into VRAM and read
// back as its format
std::shared_ptr<const DecodedTexture> TextureStore::State::decode(const TextureKey &key) {
    std::array<VramRect, kMaxLevels> levels;
    for (uint32_t l = 0; l < key.levels; l++) {
        // (the part that is read: the rest of the texture stays zero)
        levels[l] = wrapped({key.level_tbp[l], key.level_tbw[l], key.psm, 0, 0, std::max(1u, key.read_cols >> l),
                             std::max(1u, key.read_rows >> l)});
    }
    auto t = std::make_shared<DecodedTexture>();
    t->kind = is_palette(key.psm) ? TexelKind::Index8 : TexelKind::Rgba8;
    t->width_px = 1u << key.tw_log2;
    t->height_px = 1u << key.th_log2;
    t->levels = key.levels;
    t->read_cols = key.read_cols;
    t->read_rows = key.read_rows;
    size_t texels = 0;
    for (uint32_t l = 0; l < key.levels; l++) {
        t->level_start[l] = texels;
        texels += size_t(t->level_width(l)) * t->level_height(l);
    }
    if (t->kind == TexelKind::Index8) {
        t->indices.resize(texels);
    } else {
        t->rgba.resize(texels);
    }
    counts.decodes++;
    if (copied_from_uploads(key, *t)) {
        counts.decodes_copied++;
        return t;
    }
    if (read_from_blocks_sent(key, *t)) {
        counts.decodes_from_blocks++;
        return t;
    }
    write_chunks_for(key.chunks, std::span<const VramRect>(levels.data(), key.levels));
    std::vector<uint32_t> row;
    for (uint32_t l = 0; l < key.levels; l++) {
        uint32_t w = levels[l].width_px, h = levels[l].height_px;
        row.resize(w);
        for (uint32_t y = 0; y < h; y++) {
            gsn_vram_read_row(scratch.data(), key.psm, key.level_tbp[l], key.level_tbw[l], 0, y, w, row.data());
            size_t at = t->level_start[l] + size_t(y) * t->level_width(l);
            for (uint32_t x = 0; x < w; x++) {
                if (t->kind == TexelKind::Index8) {
                    t->indices[at + x] = uint8_t(row[x]);
                } else {
                    t->rgba[at + x] = rgba_of(key.psm, row[x]);
                }
            }
        }
    }
    return t;
}

// Kept as the most recently used; the least recently used let go beyond the limit (but the newest)
void TextureStore::State::keep_decoded(const TextureKey &key, std::shared_ptr<const DecodedTexture> texture) {
    decoded_bytes += texture->rgba.size() * 4 + texture->indices.size();
    decoded.emplace_front(key, std::move(texture));
    decoded_by_key[key] = decoded.begin();
    while (decoded_bytes > limits.decoded_bytes && decoded.size() > 1) {
        const Decoded &oldest = decoded.back();
        decoded_bytes -= oldest.second->rgba.size() * 4 + oldest.second->indices.size();
        decoded_by_key.erase(oldest.first);
        decoded.pop_back();
    }
}

// A CLUT load's entries read from its uploads (sorted oldest first), decoded once per load and uploads; good until the
// next call
TextureStore::State::ClutDecoded &TextureStore::State::clut_from(const std::vector<uint64_t> &ids, uint64_t tex0,
                                                                 uint64_t texclut) {
    bool csm2 = field(tex0, 55, 1) != 0;
    // (what the entries are: CBP, CPSM, CSM, 16 or 256, TEXCLUT for CSM2, and the uploads)
    std::vector<uint64_t> key = {
        (tex0 & 0x00FFFFE000000000ull) | uint64_t(has_256_entries(field(tex0, 20, 6))),
        csm2 ? (texclut & 0x3FFFFF) : 0};
    key.insert(key.end(), ids.begin(), ids.end());
    auto found = clut_decoded.find(key);
    if (found != clut_decoded.end()) {
        counts.clut_hits++;
        return found->second;
    }
    VramRect r = wrapped(clut_rect(tex0, texclut));
    write_chunks_for(ids, std::span<const VramRect>(&r, 1));
    if (clut_decoded.size() >= 4096) {
        clut_decoded.clear();
        clut_loaded = {};
    }
    ClutDecoded &decoded = clut_decoded[std::move(key)];
    decoded.values = read_clut_entries(scratch.data(), tex0, texclut);
    counts.clut_decodes++;
    return decoded;
}

// ---- The interface --------------------------------------------------------------------------------
TextureStore::TextureStore(TextureStoreLimits limits) : state_(std::make_unique<State>()) {
    state_->limits = limits;
}

TextureStore::~TextureStore() = default;
TextureStore::TextureStore(TextureStore &&) noexcept = default;
TextureStore &TextureStore::operator=(TextureStore &&) noexcept = default;

bool TextureStore::upload(const TransferRegs &regs, std::span<const uint8_t> bytes) {
    State &s = *state_;
    TransferRegs dest = destination_of(regs);
    uint32_t psm = field(dest.bitbltbuf, 56, 6);
    uint64_t width = field(dest.trxreg, 0, 12), height = field(dest.trxreg, 32, 12);
    int bits = gsn_psm_valid(psm) ? gsn_psm_bits(psm) : 0;
    uint64_t pixels = bits ? std::min(width * height, uint64_t(bytes.size()) * 8 / uint64_t(bits)) : 0;
    if (pixels == 0) {
        s.counts.uploads_refused++;
        return false;
    }
    std::span<const uint8_t> used = bytes.first(size_t((pixels * uint64_t(bits) + 7) / 8));
    s.counts.uploads++;
    s.counts.upload_bytes += used.size();
    s.last_chunk = s.keep(dest, used, pixels);
    s.own(s.last_chunk);
    return true;
}

uint64_t TextureStore::last_chunk() const {
    return state_->last_chunk;
}

bool TextureStore::upload_known(const TransferRegs &regs, std::span<const uint8_t> bytes, uint32_t block) {
    State &s = *state_;
    const TransferRegs dest = destination_of(regs);
    s.counts.uploads_known++;
    auto found = s.known.find(block);
    if (found != s.known.end() && same_regs(found->second.dest, dest) && s.upload_chunk_again(found->second.chunk)) {
        s.counts.uploads_known_again++;
        return true;
    }
    if (!upload(regs, bytes)) {
        return false;
    }
    if (s.known.size() >= 65536) {
        s.known.clear(); // (a block's id is never used again: those let go are never asked for)
    }
    s.known[block] = {dest, s.last_chunk};
    return true;
}

std::shared_ptr<const std::vector<uint8_t>> TextureStore::chunk_bytes(uint64_t chunk) const {
    auto found = state_->chunks.find(chunk);
    return found == state_->chunks.end() ? nullptr : found->second.bytes;
}

bool TextureStore::upload_again(uint64_t chunk) {
    if (!state_->upload_chunk_again(chunk)) {
        return false;
    }
    state_->counts.uploads_again++;
    return true;
}

// A kept chunk's upload made again (false: let go)
bool TextureStore::State::upload_chunk_again(uint64_t chunk) {
    auto found = chunks.find(chunk);
    if (found == chunks.end()) {
        return false;
    }
    counts.uploads++;
    counts.upload_bytes += found->second.bytes->size();
    last_chunk = chunk;
    own(chunk);
    return true;
}

std::bitset<512> TextureStore::drawn(const VramRect &rect) {
    State &s = *state_;
    VramRect r = rect;
    if (!gsn_psm_valid(r.psm)) {
        r.psm = GSN_PSMCT32; // (a format the GS does not have: all of each word taken as drawn)
    }
    uint8_t parts = word_parts(r.psm);
    State::DrawPages *mapped = nullptr;
    for (auto &entry : s.draw_pages) {
        if (entry.matches(r)) {
            mapped = &entry;
            break;
        }
    }
    if (!mapped) {
        mapped = &s.draw_pages[s.next_draw_pages];
        s.next_draw_pages ^= 1;
        mapped->rect = r;
        mapped->valid = true;
        mapped->pages.reset();
        mapped->count = 0;
        mapped->marked_at = 0;
        each_page(r, [&](uint32_t page) {
            if (!mapped->pages[page]) {
                mapped->pages.set(page);
                mapped->indices[mapped->count++] = uint16_t(page);
            }
        });
    }
    // (marked since the newest upload: every owner's pixels there are drawn over already, all a mark says)
    if (mapped->marked_at > s.last_owned) {
        return mapped->pages;
    }
    const uint64_t now = mapped->marked_at = ++s.seq;
    // (the draw writes the page's marks, not any block's owners: no block is written here; only the rectangle's pages
    // are walked, not all of them: a picture drawn again marks every batch's)
    for (uint32_t i = 0; i < mapped->count; i++) {
        uint32_t page = mapped->indices[i];
        s.changed(page);
        if (parts & kLowParts) {
            s.drawn_low_at[page] = now;
        }
        if (parts & kTopParts) {
            s.drawn_top_at[page] = now;
        }
    }
    return mapped->pages;
}

void TextureStore::copied(const TransferRegs &regs) {
    State &s = *state_;
    uint32_t width = field(regs.trxreg, 0, 12), height = field(regs.trxreg, 32, 12);
    uint32_t spsm = field(regs.bitbltbuf, 24, 6), dpsm = field(regs.bitbltbuf, 56, 6);
    VramRect dest = {field(regs.bitbltbuf, 32, 14), field(regs.bitbltbuf, 48, 6), dpsm, field(regs.trxpos, 32, 11),
                     field(regs.trxpos, 48, 11), width, height};
    if (width == 0 || height == 0 || !gsn_psm_valid(spsm) || !gsn_psm_valid(dpsm)) {
        drawn(dest);
        return;
    }
    // A copy of what uploads hold is an upload of what it writes: the source's chunks written into the scratch
    // VRAM, the copy made there as the GS makes it, and the destination's pixels read back as its upload
    const VramRect source = {field(regs.bitbltbuf, 0, 14), field(regs.bitbltbuf, 16, 6), spsm,
                             field(regs.trxpos, 0, 11), field(regs.trxpos, 16, 11), width, height};
    Owners owners = s.owners_of(wrapped(source), 0);
    if (owners.source != TextureSource::FromUploads) {
        drawn(dest);
        return;
    }
    s.sort_by_upload(owners.chunks);
    // (what it writes is a function of its registers and the chunks, oldest first, chunks never changing: a copy made
    // before from the same is its chunk again, as the upload below would find it)
    std::vector<uint64_t> key = {regs.bitbltbuf, regs.trxpos, regs.trxreg};
    key.insert(key.end(), owners.chunks.begin(), owners.chunks.end());
    auto made = s.copies_made.find(key);
    if (made != s.copies_made.end()) {
        auto c = s.chunks.find(made->second);
        if (c != s.chunks.end()) {
            s.counts.copies_as_uploads++;
            s.counts.uploads++;
            s.counts.upload_bytes += c->second.bytes->size();
            s.last_chunk = made->second;
            s.own(made->second);
            return;
        }
    }
    std::vector<uint8_t> pixels;
    if (auto as_sent = owners.chunks.size() == 1 ? s.copied_as_sent(source, dest, owners.chunks[0]) : std::nullopt) {
        pixels = std::move(*as_sent);
        s.counts.copies_as_sent++;
    } else {
        s.write_chunks(owners.chunks);
        gsn_vram_copy(s.scratch.data(), regs.bitbltbuf, regs.trxpos, regs.trxreg);
        const size_t bytes = (size_t(width) * height * uint32_t(gsn_psm_bits(dpsm)) + 7) / 8;
        pixels.resize((bytes + 15) / 16 * 16);
        const uint64_t read_from = regs.bitbltbuf >> 32; // (the destination's DBP, DBW and DPSM, as a read's source)
        const uint64_t read_at = regs.trxpos >> 32; // (DSAX and DSAY as SSAX and SSAY; read top down, left to right)
        gsn_vram_read_image(s.scratch.data(), read_from, read_at & 0x07FF07FFull, regs.trxreg, pixels.data(),
                            pixels.size() / 16);
        pixels.resize(bytes);
    }
    s.counts.copies_as_uploads++;
    if (upload(regs, pixels)) {
        if (s.copies_made.size() >= 4096) {
            s.copies_made.clear();
        }
        s.copies_made[std::move(key)] = s.last_chunk;
    }
}

bool TextureStore::read_back(const TransferRegs &regs, std::vector<uint8_t> &out) {
    State &s = *state_;
    out.clear();
    uint32_t width = field(regs.trxreg, 0, 12), height = field(regs.trxreg, 32, 12);
    uint32_t spsm = field(regs.bitbltbuf, 24, 6);
    if (width == 0 || height == 0 || !gsn_psm_valid(spsm)) {
        s.counts.read_backs_refused++;
        return false;
    }
    Owners owners = s.owners_of(wrapped({field(regs.bitbltbuf, 0, 14), field(regs.bitbltbuf, 16, 6), spsm,
                                         field(regs.trxpos, 0, 11), field(regs.trxpos, 16, 11), width, height}),
                                0);
    if (owners.source != TextureSource::FromUploads) {
        s.counts.read_backs_refused++;
        return false;
    }
    s.sort_by_upload(owners.chunks);
    s.write_chunks(owners.chunks);
    size_t bytes = (size_t(width) * height * uint32_t(gsn_psm_bits(spsm)) + 7) / 8;
    out.resize((bytes + 15) / 16 * 16);
    gsn_vram_read_image(s.scratch.data(), regs.bitbltbuf, regs.trxpos, regs.trxreg, out.data(), out.size() / 16);
    s.counts.read_backs++;
    return true;
}

bool TextureStore::read_back_uploads(const TransferRegs &regs, std::vector<uint8_t> &out) {
    State &s = *state_;
    out.clear();
    uint32_t width = field(regs.trxreg, 0, 12), height = field(regs.trxreg, 32, 12);
    uint32_t spsm = field(regs.bitbltbuf, 24, 6);
    if (width == 0 || height == 0 || !gsn_psm_valid(spsm)) {
        return false;
    }
    const VramRect r = wrapped({field(regs.bitbltbuf, 0, 14), field(regs.bitbltbuf, 16, 6), spsm,
                                field(regs.trxpos, 0, 11), field(regs.trxpos, 16, 11), width, height});
    // the uploads with a part in it that no draw has covered since
    std::vector<uint64_t> live;
    each_block(r, [&](uint32_t block, uint32_t x, uint32_t y) {
        const Cover need = cover_in_block(r, x, y);
        const uint32_t page = block / kBlocksPerPage;
        s.note_read(block);
        for (const Owner &o : s.block_owners.of(block)) {
            const Cover theirs = both(o.cover, need);
            if (any(theirs) && !s.drawn_over(page, o.seq, word_parts_in(theirs)) &&
                std::find(live.begin(), live.end(), o.chunk) == live.end()) {
                live.push_back(o.chunk);
            }
        }
        return true;
    });
    if (live.empty()) {
        return false;
    }
    s.sort_by_upload(live);
    s.write_chunks_for(live, std::span<const VramRect>(&r, 1));
    size_t bytes = (size_t(width) * height * uint32_t(gsn_psm_bits(spsm)) + 7) / 8;
    out.resize((bytes + 15) / 16 * 16);
    gsn_vram_read_image(s.scratch.data(), regs.bitbltbuf, regs.trxpos, regs.trxreg, out.data(), out.size() / 16);
    s.counts.read_backs_uploads++;
    return true;
}

TextureAnswer TextureStore::resolve(const TextureRegs &regs, uint32_t cols_read, uint32_t rows_read) {
    State &s = *state_;
    s.counts.resolves++;
    TextureAnswer answer;
    TextureKey &key = answer.key;
    key.tbp = field(regs.tex0, 0, 14);
    key.tbw = field(regs.tex0, 14, 6);
    key.psm = field(regs.tex0, 20, 6);
    key.tw_log2 = std::min(field(regs.tex0, 26, 4), kMaxSizeLog2);
    key.th_log2 = std::min(field(regs.tex0, 30, 4), kMaxSizeLog2);
    if (!gsn_psm_valid(key.psm)) {
        answer.missing = {0, kNoBlock};
        return answer;
    }
    // the levels (TEX1's MMIN a mipmap filter and MXL some), at most as many as halve the larger side to 1
    key.levels = 1;
    key.level_tbp[0] = key.tbp;
    key.level_tbw[0] = key.tbw;
    uint32_t mmin = field(regs.tex1, 6, 3), mxl = field(regs.tex1, 2, 3);
    if (mmin >= 2 && mmin <= 5 && mxl > 0) {
        key.levels = std::min({std::min(mxl, kMaxLevels - 1) + 1, std::max(key.tw_log2, key.th_log2) + 1});
        for (uint32_t l = 1; l < key.levels; l++) {
            uint64_t m = l <= 3 ? regs.miptbp1 : regs.miptbp2;
            int at = int((l - 1) % 3) * 20;
            key.level_tbp[l] = field(m, at, 14);
            key.level_tbw[l] = field(m, at + 14, 6);
        }
    }
    // the part of level 0 read: without mipmaps, and not REGION_REPEAT, the texels read in whole pages
    key.read_cols = 1u << key.tw_log2;
    key.read_rows = 1u << key.th_log2;
    if (key.levels == 1 && field(regs.clamp, 0, 2) != 3) {
        uint32_t pw = page_width_px(key.psm);
        key.read_cols = std::min(key.read_cols, (std::clamp(cols_read, 1u, key.read_cols) + pw - 1) / pw * pw);
    }
    if (key.levels == 1 && field(regs.clamp, 2, 2) != 3) {
        uint32_t ph = page_height_px(key.psm);
        key.read_rows = std::min(key.read_rows, (std::clamp(rows_read, 1u, key.read_rows) + ph - 1) / ph * ph);
    }
    // the question's answer kept, while what it read answers the same; else the walk, kept
    Owners walked;
    if (const KeptAnswer *kept = s.kept_answer(key)) {
        s.counts.resolves_kept++;
        if (s.watching) {
            s.note_reads(kept->read);
        }
        walked.source = kept->source;
        walked.missing = kept->missing;
        walked.chunks = kept->chunks;
    } else {
        LevelsWalked levels = s.walk_levels(key);
        s.keep_answer(key, levels);
        walked = std::move(levels.owners);
    }
    if (walked.source != TextureSource::FromUploads) {
        answer.source = walked.source;
        answer.missing = walked.missing;
        key = TextureKey{};
        return answer;
    }
    key.chunks = std::move(walked.chunks);
    s.sort_by_upload(key.chunks);
    answer.source = TextureSource::FromUploads;
    auto found = s.decoded_by_key.find(key);
    if (found != s.decoded_by_key.end()) {
        s.counts.decode_hits++;
        s.decoded.splice(s.decoded.begin(), s.decoded, found->second);
        answer.texture = found->second->second;
        return answer;
    }
    answer.texture = s.decode(key);
    s.keep_decoded(key, answer.texture);
    return answer;
}

std::optional<TextureSource> TextureStore::load_clut(uint64_t tex0, uint64_t texclut) {
    State &s = *state_;
    uint32_t psm = field(tex0, 20, 6), cbp = field(tex0, 37, 14), cld = field(tex0, 61, 3);
    if (!is_palette(psm)) {
        return std::nullopt;
    }
    switch (cld) {
    case 1:
        break;
    case 2:
    case 3:
        s.changed(kClutPage);
        s.clut_cbp[cld - 2] = cbp;
        break;
    case 4:
    case 5:
        s.note_read(kClutBlock); // (the CBP compared is the mirror's)
        if (s.clut_cbp[cld - 4] == cbp) {
            return std::nullopt;
        }
        s.changed(kClutPage);
        s.clut_cbp[cld - 4] = cbp;
        break;
    default:
        return std::nullopt;
    }
    s.counts.clut_loads++;
    Owners owners = s.owners_of(wrapped(clut_rect(tex0, texclut)), 0);
    bool from_uploads = owners.source == TextureSource::FromUploads;
    if (!from_uploads) {
        s.note_read(kClutBlock); // (the entries not loaded keep the mirror's)
    }
    s.note_write(kClutBlock);
    bool ct32 = field(tex0, 51, 4) == 0;
    uint32_t entries = has_256_entries(psm) ? 256 : 16;
    s.changed(kClutPage);
    // (the entries' halfwords are one run, whatever the format and CSA; PSMCT32's upper halves 256 on)
    const uint32_t first = clut_halfword(tex0, 0);
    if (!from_uploads) {
        s.clut_loaded = {};
        s.unload_mirror(first, entries);
        if (ct32) {
            s.unload_mirror(first + 256, entries);
        }
        return owners.source;
    }
    s.sort_by_upload(owners.chunks);
    State::ClutDecoded &decoded = s.clut_from(owners.chunks, tex0, texclut);
    if (s.clut_loaded.holds(first, entries, ct32) && s.clut_loaded.decoded == &decoded) {
        return owners.source; // (the same entries where they are already)
    }
    s.clut_loaded = {&decoded, first, entries, ct32};
    std::array<uint16_t, 256> low, high;
    for (uint32_t i = 0; i < 256; i++) {
        low[i] = uint16_t(decoded.values[i]);
        high[i] = uint16_t(decoded.values[i] >> 16);
    }
    s.load_mirror(first, std::span<const uint16_t>(low).first(entries));
    if (ct32) {
        s.load_mirror(first + 256, std::span<const uint16_t>(high).first(entries));
    }
    return owners.source;
}

uint64_t TextureStore::clut_changes() const {
    return state_->clut_version;
}

const ClutColours &TextureStore::clut_colours(uint64_t tex0, uint64_t texa) const {
    const State &s = *state_;
    s.note_read(kClutBlock);
    // (asked again for each batch of a texture through the CLUT: the last answer kept while the mirror and what is
    // read of TEX0 (PSM, CPSM, CSA) and TEXA are the same)
    const uint64_t read_of_tex0 = tex0 & (0x3Full << 20 | 0xFull << 51 | 0x1Full << 56);
    const uint64_t read_of_texa = texa & (0xFFull | 1ull << 15 | 0xFFull << 32);
    if (s.clut_kept_version == s.clut_version && s.clut_kept_tex0 == read_of_tex0 && s.clut_kept_texa == read_of_texa) {
        return s.clut_kept;
    }
    const uint32_t entries = has_256_entries(field(tex0, 20, 6)) ? 256 : 16;
    const bool ct32 = field(tex0, 51, 4) == 0;
    // (one run of halfwords: load_clut)
    const uint32_t first = clut_halfword(tex0, 0);
    // (a texture's palette is loaded again for each batch of it: the colours made for it before)
    State::ClutDecoded *const loaded_whole =
        s.clut_loaded.holds(first, entries, ct32) ? s.clut_loaded.decoded : nullptr;
    const uint64_t texa_in_colours = ct32 ? 0 : read_of_texa;
    if (loaded_whole && loaded_whole->colours && loaded_whole->colours_texa == texa_in_colours) {
        return *loaded_whole->colours;
    }
    ClutColours out;
    const uint16_t *low = &s.clut[first];
    auto loaded = [&](uint32_t at) {
        const auto marks = s.clut_unloaded.begin() + at;
        return std::find(marks, marks + entries, true) == marks + entries;
    };
    if (ct32) {
        const uint16_t *high = &s.clut[first + 256];
        for (uint32_t i = 0; i < entries; i++) {
            out.rgba[i] = uint32_t(low[i]) | uint32_t(high[i]) << 16;
        }
    } else {
        const uint32_t alpha_set = field(texa, 32, 8) << 24, alpha_clear = field(texa, 0, 8) << 24;
        const uint32_t alpha_black = field(texa, 15, 1) ? 0 : alpha_clear;
        for (uint32_t i = 0; i < entries; i++) {
            const uint32_t v = low[i];
            const uint32_t alpha = v & 0x8000 ? alpha_set : (v & 0x7FFF) == 0 ? alpha_black : alpha_clear;
            out.rgba[i] = (v & 0x1F) << 3 | (v & 0x3E0) << 6 | (v & 0x7C00) << 9 | alpha;
        }
    }
    out.from_uploads = loaded(first) && (!ct32 || loaded(first + 256));
    for (size_t i = 0; i < out.rgba.size(); i += 2) {
        out.hash = mix(out.hash, uint64_t(out.rgba[i]) | uint64_t(out.rgba[i + 1]) << 32);
    }
    if (loaded_whole) {
        loaded_whole->colours = out;
        loaded_whole->colours_texa = texa_in_colours;
        return *loaded_whole->colours;
    }
    s.clut_kept = out;
    s.clut_kept_version = s.clut_version;
    s.clut_kept_tex0 = read_of_tex0;
    s.clut_kept_texa = read_of_texa;
    return s.clut_kept;
}

std::vector<uint8_t> TextureStore::vram_image() {
    State &s = *state_;
    for (uint32_t block = 0; block <= kClutBlock; block++) {
        s.note_read(block); // (the whole store is read)
    }
    std::vector<uint64_t> ids;
    ids.reserve(s.chunks.size());
    for (const auto &[id, c] : s.chunks) {
        ids.push_back(id);
    }
    s.sort_by_upload(ids);
    std::fill(s.scratch.begin(), s.scratch.end(), uint8_t(0));
    s.write_chunks(ids);
    std::vector<uint8_t> image = s.scratch;
    s.decoded.clear(); // (the scratch is not what any decode left: none is found by it, but say so plainly)
    s.decoded_by_key.clear();
    s.decoded_bytes = 0;
    return image;
}

void TextureStore::restore_vram(std::span<const uint8_t> vram) {
    forget();
    if (vram.size() != GSN_VRAM_BYTES) {
        return;
    }
    const uint64_t whole = uint64_t(16) << 16 | uint64_t(GSN_PSMCT32) << 24; // (BP 0, BW 16, PSMCT32)
    const uint64_t size = 1024 | uint64_t(1024) << 32;
    std::vector<uint8_t> bytes(GSN_VRAM_BYTES);
    gsn_vram_read_image(vram.data(), whole, 0, size, bytes.data(), bytes.size() / 16);
    upload({whole << 32, 0, size}, bytes);
}

TextureSource TextureStore::page_source(uint32_t page) const {
    if (page >= kPages) {
        return TextureSource::NotUploaded;
    }
    return state_->owners_of({page * kBlocksPerPage, 1, GSN_PSMCT32, 0, 0, 64, 32}, 0).source;
}

TextureStore::ClutState TextureStore::clut_state() const {
    const State &s = *state_;
    s.note_read(kClutBlock);
    ClutState c;
    c.clut = s.clut;
    for (size_t i = 0; i < 512; i++) {
        c.unloaded[i] = s.clut_unloaded[i] ? 1 : 0;
    }
    c.cbp = s.clut_cbp;
    return c;
}

void TextureStore::set_clut_state(const ClutState &c) {
    State &s = *state_;
    s.note_write(kClutBlock);
    s.changed(kClutPage);
    s.clut_loaded = {};
    s.clut = c.clut;
    for (size_t i = 0; i < 512; i++) {
        s.clut_unloaded[i] = c.unloaded[i] != 0;
    }
    s.clut_version++;
    s.clut_cbp = c.cbp;
}

void TextureStore::forget() {
    const State &old = *state_;
    auto fresh = std::make_unique<State>();
    fresh->limits = old.limits;
    fresh->counts = old.counts; // (the counts go on: --stats's)
    fresh->next_chunk = old.next_chunk; // (a chunk's id is never used again, so a read's signature can't match a new chunk)
    // (a watch goes on: every block is the empty store's now, so nothing read before it is what it reads)
    fresh->watching = old.watching;
    fresh->read_now = old.read_now;
    fresh->written_in_stretch.fill(~0u);
    state_ = std::move(fresh);
}

uint64_t TextureStore::page_signature(uint32_t page) const {
    return page <= kClutPage ? state_->signature_of(page) : 0;
}

void TextureStore::watch_reads() {
    State &s = *state_;
    s.written_in_stretch.fill(0);
    s.read_now = PagesRead{};
    s.watching = true;
}

PagesRead TextureStore::reads_watched() {
    State &s = *state_;
    s.watching = false;
    PagesRead read = s.read_now;
    s.read_now = PagesRead{};
    return read;
}

bool TextureStore::unchanged(const PagesRead &read) const {
    const State &s = *state_;
    for (uint32_t page = 0; page <= kClutPage; page++) {
        if (read.pages[page] && s.signature_of(page) != read.signatures[page]) {
            return false;
        }
    }
    return true;
}

TextureStoreCounts TextureStore::counts() const {
    const State &s = *state_;
    TextureStoreCounts c = s.counts;
    c.chunks_kept = s.chunks.size();
    c.chunk_bytes_kept = s.chunk_bytes;
    c.decoded_bytes_kept = s.decoded_bytes;
    return c;
}

} // namespace pcr
