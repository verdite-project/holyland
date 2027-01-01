/* coop_figure.c: PC-only. (game/coop_figure.h)
   The offsets are of PoolPartFile, PoolPart, PoolPartMaterial (core/game.h), ModelFile (model/model.h) and TextureHeader
   (gfx/texture.h); the block of a strip is laid out as the creatures' own are (VU1 program 0x280, vu1_hle_280.c). */
#include <string.h>

#include "coop_figure.h"

#define QW 16u
#define STRIP_MOST 29u /* vertices in one block, as the creatures' files have at most */
#define BONES_MOST 7u  /* of one piece */
#define PARTS_AT 0x210u
#define PART_BYTES 0x50u
#define POINT_BYTES 0x20u
#define STRIP_HEAD_BYTES 0x20u
#define BLOCK_HEAD_QW 11u /* the DMA tag, the two unpacks with the GS registers, the two GIF tags */
#define NO_PARENT 0xFFu

/* GS memory a creature's own textures have (chr/c0072.chr fills it): six of 0x80 blocks, then their palettes */
#define TEXTURE_BLOCK 0x3540u
#define TEXTURE_BLOCKS 0x80u
#define CLUT_BLOCK (TEXTURE_BLOCK + COOP_PIECE_COUNT * TEXTURE_BLOCKS)
#define CLUT_BLOCKS 4u
/* An untextured strip (the dark skin) gets a flat picture that leaves its colour as it is: the creatures' drawing has a
   texture everywhere. 8 x 8 texels of 32 bits, each half (0x80 is 1): the
   world's lights are about twice the Equip screen's, and the figure is to stay dark. */
#define PLAIN_BLOCK (CLUT_BLOCK + COOP_PIECE_COUNT * CLUT_BLOCKS)
#define PLAIN_TEX0 (PLAIN_BLOCK | 1ull << 14 | 3ull << 26 | 3ull << 30 | 1ull << 34)
#define PLAIN_SIDE 8u
#define PLAIN_BYTES (PLAIN_SIDE * PLAIN_SIDE * 4)
#define PRIM_TEXTURED 0x10u
/* the picture the world's shiny creatures mirror, as their files name it, and the filter they name with it */
#define MIRROR_TEX0 0x8007CC05DD30BC40ull
#define TEX1_LINEAR 0x60u
#define GS_TEX0_1 0x06u
#define GS_TEX0_2 0x07u
#define GS_TEX1_1 0x14u
#define GS_TEX1_2 0x15u
#define PRIM_FOG_AND_BLEND 0x60u /* the creatures' strips have both */
#define PRIM_CONTEXT_2 0x200u
#define VIF_MSCAL_280 0x15000280u
#define VIF_MSCNT 0x17000000u

typedef struct {
    uint8_t count;
    uint8_t bones[BONES_MOST];
} PieceBones;

/* PoolSlot_LoadGroup's groups */
static const PieceBones piece_bones[COOP_PIECE_COUNT] = {
    {7, {0, 1, 2, 3, 4, 5, 6}}, {4, {7, 8, 11, 16}}, {2, {9, 10}}, {6, {17, 18, 19, 12, 13, 14}}, {2, {15, 20}}, {1, {20}},
};

/* one bone's mesh, checked */
typedef struct {
    const uint8_t *strips;
    const uint8_t *points;
    const uint8_t *normals;
    uint32_t strip_count, point_count, normal_count;
    uint32_t parent_points, parent_normals; /* the first ones follow the parent bone */
    uint8_t parent;
    uint8_t piece;
    uint8_t side;         /* of a hand */
    CoopHandShape closes; /* (anything but a hand: open) */
    float holds_radius;
} BoneMesh;

typedef struct {
    BoneMesh bones[COOP_FIGURE_BONES];
    const uint8_t *textures[COOP_PIECE_COUNT]; /* a TextureHeader; NULL: the piece is not there */
    uint32_t texture_bytes[COOP_PIECE_COUNT], clut_bytes[COOP_PIECE_COUNT];
    size_t model_bytes, table_bytes;
} Figure;

static uint32_t get32(const uint8_t *at) {
    uint32_t v;
    memcpy(&v, at, 4);
    return v;
}

static uint16_t get16(const uint8_t *at) {
    uint16_t v;
    memcpy(&v, at, 2);
    return v;
}

static uint64_t get64(const uint8_t *at) {
    uint64_t v;
    memcpy(&v, at, 8);
    return v;
}

static void put32(uint8_t *at, uint32_t v) {
    memcpy(at, &v, 4);
}

static void put64(uint8_t *at, uint64_t v) {
    memcpy(at, &v, 8);
}

/* whether count things of size bytes lie at offset in a file of that many bytes */
static int fits(size_t file, uint64_t offset, uint64_t count, uint64_t size) {
    return offset <= file && count <= (file - offset) / size;
}

/* the blocks a strip of n vertices takes: each after the first starts with the last two of the one before */
static uint32_t strip_blocks(uint32_t n) {
    return n < 3 ? 0 : (n - 3) / (STRIP_MOST - 2) + 1;
}

static size_t strip_bytes(uint32_t n) {
    uint32_t blocks = strip_blocks(n);
    return blocks == 0 ? 0 : ((size_t)blocks * (BLOCK_HEAD_QW + 1) + ((size_t)n + 2 * (blocks - 1)) * 4) * QW;
}

/* Checks every strip of the mesh, which has the rest of the file to lie in, and counts its blocks. */
static int check_strips(const BoneMesh *mesh, const uint8_t *end, uint32_t *blocks, size_t *bytes) {
    const uint8_t *at = mesh->strips;
    uint32_t i, k;

    for (i = 0; i < mesh->strip_count; i++) {
        uint32_t n;
        if ((size_t)(end - at) < STRIP_HEAD_BYTES) {
            return 0;
        }
        n = get16(at);
        at += STRIP_HEAD_BYTES;
        if ((size_t)(end - at) / POINT_BYTES < n) {
            return 0;
        }
        for (k = 0; k < n; k++, at += POINT_BYTES) {
            if (get16(at) >= mesh->point_count || get16(at + 2) >= mesh->normal_count) {
                return 0;
            }
        }
        *blocks += strip_blocks(n);
        *bytes += strip_bytes(n);
    }
    return *blocks < 0x7FF; /* ModelPart.data_count's 11 bits */
}

static int read_texture(const CoopPieceFile *file, uint32_t offset, Figure *figure, int piece) {
    const uint8_t *head;
    uint64_t tex0;
    uint32_t format, texels, image, clut;

    if (!fits(file->size, offset, 1, 0x20)) {
        return 0;
    }
    head = file->data + offset;
    tex0 = get64(head + 0x10);
    format = (uint32_t)(tex0 >> 20) & 0x3F;
    texels = ((tex0 >> 26) & 15) > 10 || ((tex0 >> 30) & 15) > 10 ? 0 : 1u << (((tex0 >> 26) & 15) + ((tex0 >> 30) & 15));
    if (texels == 0 || (format != 0x13 && format != 0x14) || ((tex0 >> 51) & 15) != 0) {
        return 0; /* (8 or 4 bits a texel with a 32-bit palette is all the pieces have) */
    }
    image = format == 0x13 ? texels : texels / 2;
    clut = format == 0x13 ? 1024 : 64;
    if (image > TEXTURE_BLOCKS * 256 || image % QW != 0 || get32(head + 4) != image || !fits(file->size, (uint64_t)offset + 0x20, 1, image + clut)) {
        return 0;
    }
    figure->textures[piece] = head;
    figure->texture_bytes[piece] = image;
    figure->clut_bytes[piece] = clut;
    figure->table_bytes += 0x10 + 14 * QW + image + clut; /* its entry and its chunk */
    return 1;
}

static int read_piece(const CoopPieceFile *file, int piece, Figure *figure) {
    const PieceBones *bones = &piece_bones[piece];
    const uint8_t *parts;
    size_t size;
    uint32_t parts_at, records_end, count, i;

    if (file->size < 0x10) {
        return 0;
    }
    parts_at = get32(file->data + 4);
    if (!read_texture(file, get32(file->data + 12), figure, piece) || !fits(file->size, parts_at, 1, 0x10)) {
        return 0;
    }
    parts = file->data + parts_at;
    size = file->size - parts_at;
    records_end = get32(parts);
    count = get32(parts + 8);
    if (count == 0 || count > bones->count || !fits(size, 0x10, count, PART_BYTES) || records_end > size || records_end < count * QW) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        const uint8_t *part = parts + 0x10 + i * PART_BYTES;
        const uint8_t *record = parts + records_end - (count - i) * QW;
        BoneMesh *mesh = &figure->bones[bones->bones[i]];
        uint32_t strips = get32(part + 0x34), points = get32(part + 0x3C), normals = get32(part + 0x44);
        uint32_t blocks = 0;

        memset(mesh, 0, sizeof(*mesh));
        mesh->piece = (uint8_t)piece;
        mesh->parent = NO_PARENT;
        mesh->strip_count = get16(part + 0x30);
        mesh->point_count = get16(part + 0x38);
        mesh->normal_count = get16(part + 0x40);
        if (!fits(size, strips, 1, 1) || !fits(size, points, mesh->point_count, QW) || !fits(size, normals, mesh->normal_count, QW)) {
            return 0;
        }
        mesh->strips = parts + strips;
        mesh->points = parts + points;
        mesh->normals = parts + normals;
        if (piece < COOP_PIECE_WEAPON && (int32_t)get32(record) > 0) {
            uint32_t parent = get32(record + 8);
            if (parent >= bones->count) {
                return 0;
            }
            mesh->parent = bones->bones[parent];
            mesh->parent_points = get32(record);
            mesh->parent_normals = get32(record + 4);
        }
        if (!check_strips(mesh, parts + size, &blocks, &figure->model_bytes)) {
            return 0;
        }
    }
    return 1;
}

static void close_hands(const CoopGrips *grips, Figure *figure) {
    static const uint8_t hands[2] = {14, 19}; /* by COOP_ARM_RIGHT and _LEFT */
    uint8_t side;

    for (side = 0; side < 2; side++) {
        BoneMesh *hand = &figure->bones[hands[side]];
        hand->side = side;
        hand->closes = grips->shape[side];
        hand->holds_radius = grips->radius;
    }
}

static int read_figure(const CoopPieceFile pieces[COOP_PIECE_COUNT], Figure *figure) {
    int i;

    memset(figure, 0, sizeof(*figure));
    figure->model_bytes = PARTS_AT + COOP_FIGURE_BONES * QW;
    figure->table_bytes = QW + QW + 8 * QW + PLAIN_BYTES; /* its head, the plain picture's entry and chunk */
    for (i = 0; i < COOP_FIGURE_BONES; i++) {
        figure->bones[i].parent = NO_PARENT;
    }
    for (i = 0; i < COOP_PIECE_COUNT; i++) {
        if (pieces[i].data != NULL && !read_piece(&pieces[i], i, figure)) {
            return 0;
        }
    }
    return 1;
}

static uint64_t piece_tex0(const Figure *figure, int piece) {
    uint64_t tex0 = get64(figure->textures[piece] + 0x10);
    tex0 &= ~(0x3FFFull | 0x3FFFull << 37 | 7ull << 61);
    return tex0 | (TEXTURE_BLOCK + (uint64_t)piece * TEXTURE_BLOCKS) | (uint64_t)(CLUT_BLOCK + (uint32_t)piece * CLUT_BLOCKS) << 37 | 4ull << 61;
}

/* a point and a normal as the file has them, or where a closing hand takes them; the wrist's points are the forearm's */
static void put_place(uint8_t *at, const BoneMesh *mesh, uint32_t place, uint32_t normal, int on_parent) {
    float point[3], faces[3];

    memcpy(point, mesh->points + place * QW, sizeof(point));
    memcpy(faces, mesh->normals + normal * QW, sizeof(faces));
    if (!on_parent) {
        CoopHand_Close(mesh->side, mesh->closes, mesh->holds_radius, point, faces);
    }
    memcpy(at, point, sizeof(point));
    memcpy(at + 16, faces, sizeof(faces));
}

/* one vertex: position, normal and the bone it follows, texture place, colour */
static uint8_t *put_vertex(uint8_t *at, const BoneMesh *mesh, const uint8_t *point, int first_two) {
    uint32_t place = get16(point), normal = get16(point + 2);
    /* the matrix set, chosen for the whole vertex: the points' own count says which bone it hangs on */
    int on_parent = mesh->parent != NO_PARENT && place < mesh->parent_points;

    put_place(at, mesh, place, normal, on_parent);
    put32(at + 12, 0x3F800000u);
    put32(at + 28, first_two ? 0x8000u : 0);
    memcpy(at + 32, point + 8, 8);
    put32(at + 40, 0x3F800000u);
    put32(at + 44, on_parent ? 1u : 0);
    memcpy(at + 48, point + 16, 16);
    return at + 64;
}

/* a GS register pair behind its GIF tag: a texture and its filter */
static void put_texture(uint8_t *at, uint64_t tex0, uint32_t tex0_reg, uint32_t tex1_reg) {
    put32(at, 0x8002u);
    put32(at + 4, 0x10000000u);
    put32(at + 8, 0xEu);
    put64(at + 16, tex0);
    put64(at + 24, tex0_reg);
    put64(at + 32, TEX1_LINEAR);
    put64(at + 40, tex1_reg);
}

/* The blocks of one strip at out (cleared); how many bytes they take. A part's first block starts the VU1 program, the
   others go on with it. */
static size_t put_strip(uint8_t *out, const BoneMesh *mesh, const uint8_t *strip, uint64_t tex0, int starts_part) {
    uint32_t left = get16(strip), prim = (get16(strip + 6) & 0x7FF) | PRIM_FOG_AND_BLEND;
    int mirrors = get64(strip + 0x10) != 0;
    const uint8_t *point = strip + STRIP_HEAD_BYTES;
    uint8_t *at = out;

    if (left < 3) {
        return 0;
    }
    if (!(prim & PRIM_TEXTURED)) {
        prim |= PRIM_TEXTURED;
        tex0 = PLAIN_TEX0;
    }
    for (;;) {
        uint32_t n = left < STRIP_MOST ? left : STRIP_MOST, k;
        uint32_t quadwords = BLOCK_HEAD_QW + n * 4 + 1;
        uint8_t *vertex = at + BLOCK_HEAD_QW * QW;

        put32(at, 0x10000000u | (quadwords - 1));
        put32(at + 1 * QW + 12, 0x6C06C0A0u); /* UNPACK six quadwords to TOP+0xA0 */
        put_texture(at + 2 * QW, tex0, GS_TEX0_1, GS_TEX1_1);
        if (mirrors) {
            put_texture(at + 5 * QW, MIRROR_TEX0, GS_TEX0_2, GS_TEX1_2);
        }
        put32(at + 8 * QW + 12, 0x6C00C000u | (2 + n * 4) << 16); /* UNPACK the tags and vertices to TOP */
        put32(at + 9 * QW, 0x8000u | n);
        put32(at + 9 * QW + 4, 0x30004000u | prim << 15);
        put32(at + 9 * QW + 8, 0x412u);
        put32(at + 10 * QW, 0x8000u | n);
        put32(at + 10 * QW + 4, 0x31004000u | (prim | PRIM_CONTEXT_2) << 15);
        put32(at + 10 * QW + 8, 0x412u);
        for (k = 0; k < n; k++) {
            vertex = put_vertex(vertex, mesh, point + k * POINT_BYTES, k < 2);
        }
        put32(vertex + 12, starts_part && at == out ? VIF_MSCAL_280 : VIF_MSCNT);
        at += quadwords * QW;
        if (n == left) {
            return (size_t)(at - out);
        }
        left -= n - 2;
        point += (n - 2) * POINT_BYTES;
    }
}

static size_t put_model(const Figure *figure, uint8_t *out) {
    size_t at = PARTS_AT + COOP_FIGURE_BONES * QW;
    uint32_t bone, i;

    out[4] = COOP_FIGURE_BONES;
    for (bone = 0; bone < COOP_FIGURE_BONES; bone++) {
        const BoneMesh *mesh = &figure->bones[bone];
        const uint8_t *strip = mesh->strips;
        uint8_t *part = out + PARTS_AT + bone * QW;
        uint32_t blocks = 0;

        put32(part, (uint32_t)at);
        part[7] = mesh->parent;
        for (i = 0; i < mesh->strip_count; i++) {
            at += put_strip(out + at, mesh, strip, piece_tex0(figure, mesh->piece), blocks == 0);
            blocks += strip_blocks(get16(strip));
            strip += STRIP_HEAD_BYTES + get16(strip) * POINT_BYTES;
        }
        part[4] = (uint8_t)blocks;
        part[5] = (uint8_t)(blocks >> 8);
    }
    put32(out, (uint32_t)at);
    return at;
}

/* the GS registers of one picture's transfer (Texture_BuildPacket's), and the tag of its data */
static uint8_t *put_transfer(uint8_t *at, uint64_t bitbltbuf, uint32_t width, uint32_t height, uint32_t quadwords, int last) {
    put64(at, 0x1000000000000004ull);
    put64(at + 8, 0xE);
    put64(at + 16, bitbltbuf);
    put64(at + 24, 0x50);
    put64(at + 40, 0x51);
    put64(at + 48, width | (uint64_t)height << 32);
    put64(at + 56, 0x52);
    put64(at + 72, 0x53);
    put64(at + 80, quadwords | (last ? 0x8000u : 0) | 0x0800000000000000ull);
    return at + 96;
}

/* the plain picture's chunk at `to`; its bytes */
static size_t put_plain(uint8_t *to) {
    uint32_t total = 6 + PLAIN_BYTES / QW, i;

    put32(to, (total + 1) | 0x70000000u);
    put32(to + QW + 12, total | 0x51000000u);
    to = put_transfer(to + 2 * QW, (uint64_t)PLAIN_BLOCK << 32 | 1ull << 48, PLAIN_SIDE, PLAIN_SIDE, PLAIN_BYTES / QW, 1);
    for (i = 0; i < PLAIN_BYTES; i++) {
        to[i] = i % 4 == 3 ? 0x80 : 0x40;
    }
    return (size_t)(total + 2) * QW;
}

static size_t put_textures(const Figure *figure, uint8_t *out) {
    uint32_t count = 1, i, entry = 0;
    size_t at;

    for (i = 0; i < COOP_PIECE_COUNT; i++) {
        count += figure->textures[i] != NULL;
    }
    put32(out + 4, count);
    at = (1 + count) * QW;
    put32(out + QW + entry++ * QW, (uint32_t)at);
    at += put_plain(out + at);
    for (i = 0; i < COOP_PIECE_COUNT; i++) {
        const uint8_t *head = figure->textures[i];
        uint64_t tex0;
        uint32_t image, clut, total, wide_clut;
        uint8_t *to;

        if (head == NULL) {
            continue;
        }
        tex0 = piece_tex0(figure, (int)i);
        image = figure->texture_bytes[i];
        clut = figure->clut_bytes[i];
        wide_clut = clut == 1024 ? 16 : 8;
        total = (image + clut) / QW + 12;
        put32(out + QW + entry++ * QW, (uint32_t)at);
        to = out + at;
        put32(to, (total + 1) | 0x70000000u);
        put32(to + QW + 12, total | 0x51000000u); /* DIRECT */
        to = put_transfer(to + 2 * QW, (tex0 & 0x3FFF) << 32 | ((tex0 >> 14) & 0x3F) << 48 | ((tex0 >> 20) & 0x3F) << 56,
                          1u << ((tex0 >> 26) & 15), 1u << ((tex0 >> 30) & 15), image / QW, 0);
        memcpy(to, head + 0x20, image);
        to = put_transfer(to + image, ((tex0 >> 37) & 0x3FFF) << 32 | 1ull << 48, wide_clut, clut / 4 / wide_clut, clut / QW, 1);
        memcpy(to, head + 0x20 + image, clut);
        at += (size_t)(total + 2) * QW;
    }
    put32(out, (uint32_t)at);
    return at;
}

size_t CoopFigure_Room(const CoopPieceFile pieces[COOP_PIECE_COUNT]) {
    Figure figure;

    return read_figure(pieces, &figure) ? figure.model_bytes + figure.table_bytes : 0;
}

size_t CoopFigure_Build(const CoopPieceFile pieces[COOP_PIECE_COUNT], const CoopGrips *grips, uint8_t *out, size_t room, size_t *textures_at) {
    Figure figure;

    if (!read_figure(pieces, &figure) || figure.model_bytes + figure.table_bytes > room) {
        return 0;
    }
    close_hands(grips, &figure);
    memset(out, 0, figure.model_bytes + figure.table_bytes);
    *textures_at = put_model(&figure, out);
    return *textures_at + put_textures(&figure, out + *textures_at);
}

uint32_t CoopFigure_WeaponPoints(const CoopPieceFile *weapon, int part, const uint8_t **points) {
    CoopPieceFile pieces[COOP_PIECE_COUNT] = {{0}};
    const BoneMesh *mesh;
    Figure figure;

    pieces[COOP_PIECE_WEAPON] = *weapon;
    if (part < 0 || part >= piece_bones[COOP_PIECE_WEAPON].count || !read_figure(pieces, &figure)) {
        return 0;
    }
    mesh = &figure.bones[piece_bones[COOP_PIECE_WEAPON].bones[part]];
    *points = mesh->points;
    return mesh->point_count;
}
