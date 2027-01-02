/* coop_figure_test: the Equip screen's pieces made into a creature's model (game/coop_figure.h). A made-up piece, the
   same with bytes changed and cut short, and, given a folder, every *.mod in it (the disc's own menu/equip files). */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_figure.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))
#define PIECE_BYTES 8192

static uint32_t get32(const uint8_t *at) {
    uint32_t v;
    memcpy(&v, at, 4);
    return v;
}

static void put32(uint8_t *at, uint32_t v) {
    memcpy(at, &v, 4);
}

/* a head: two parts, the second's first point following the first's bone, each a strip of 40 vertices over 4 points */
static size_t make_head(uint8_t *file) {
    enum { STRIP = 0x200, POINTS = 0x900, TEXTURE = 0xA00 };
    uint8_t *parts = file + 0x10;
    uint64_t tex0 = 0x13ull << 20 | 2ull << 14 | 6ull << 26 | 6ull << 30;
    int i;

    memset(file, 0, PIECE_BYTES);
    put32(file + 4, 0x10);
    put32(file + 12, TEXTURE);
    put32(parts, 0x10 + 2 * 0x50 + 2 * 16);
    put32(parts + 8, 2);
    for (i = 0; i < 2; i++) {
        uint8_t *part = parts + 0x10 + i * 0x50;
        put32(part + 0x30, 1);
        put32(part + 0x34, STRIP);
        put32(part + 0x38, 4);
        put32(part + 0x3C, POINTS);
        put32(part + 0x40, 4);
        put32(part + 0x44, POINTS);
    }
    put32(parts + 0x10 + 2 * 0x50 + 16, 1); /* the second part's record: one point of the parent, slot 0 of the group */
    put32(parts + STRIP, 40);
    put32(parts + STRIP + 4, 0x1C << 16);
    for (i = 0; i < 40; i++) {
        put32(parts + STRIP + 0x20 + i * 0x20, (uint32_t)(i % 4) | (uint32_t)(i % 4) << 16);
    }
    put32(file + TEXTURE + 4, 4096);
    memcpy(file + TEXTURE + 0x10, &tex0, 8);
    return TEXTURE + 0x20 + 4096 + 1024;
}

/* walks the file as Model_SetUpSkinned and the DMA controller do: every block inside it */
static uint32_t walk(const uint8_t *file, size_t model_bytes, size_t all_bytes) {
    const uint8_t *table = file + model_bytes;
    uint32_t vertices = 0, i, j;

    CHECK(get32(file) == model_bytes && file[4] == COOP_FIGURE_BONES);
    for (i = 0; i < COOP_FIGURE_BONES; i++) {
        const uint8_t *part = file + 0x210 + i * 16;
        size_t at = get32(part);
        uint32_t blocks = part[4] | (uint32_t)part[5] << 8;

        CHECK(part[7] == 0xFF || part[7] < COOP_FIGURE_BONES);
        for (j = 0; j < blocks; j++) {
            uint32_t quadwords, n;
            CHECK(at % 16 == 0 && at + 16 <= model_bytes);
            quadwords = (get32(file + at) & 0xFFFF) + 1;
            CHECK(at + quadwords * 16 <= model_bytes);
            n = get32(file + at + 9 * 16) & 0x7FFF;
            CHECK(n >= 3 && n <= 30 && quadwords == 12 + n * 4);
            CHECK(get32(file + at + quadwords * 16 - 4) == (j == 0 ? 0x15000280u : 0x17000000u));
            vertices += n;
            at += quadwords * 16;
        }
    }
    CHECK(get32(table) == all_bytes - model_bytes);
    for (i = 0; i < get32(table + 4); i++) {
        size_t at = get32(table + 16 + i * 16);
        CHECK(at + ((get32(table + at) & 0xFFFF) + 1) * 16 <= all_bytes - model_bytes);
    }
    return vertices;
}

/* builds with exact room, so that the sanitizer sees any byte past it; the vertices, or 0: refused */
static uint32_t build(const CoopPieceFile pieces[COOP_PIECE_COUNT]) {
    const CoopGrips grips = {{COOP_HAND_FIST, COOP_HAND_HOLDS}, 1.5f};
    size_t room = CoopFigure_Room(pieces), textures = 0;
    uint8_t *out;
    uint32_t vertices;

    if (room == 0) {
        return 0;
    }
    out = malloc(room);
    CHECK(out != NULL);
    CHECK(CoopFigure_Build(pieces, &grips, out, room - 1, &textures) == 0);
    CHECK(CoopFigure_Build(pieces, &grips, out, room, &textures) == room);
    vertices = walk(out, textures, room);
    free(out);
    return vertices;
}

static void try_changed(const uint8_t *head, size_t size) {
    unsigned built = 0;
    int round;

    srand(1);
    for (round = 0; round < 20000; round++) {
        CoopPieceFile pieces[COOP_PIECE_COUNT] = {{0}};
        size_t length = round % 4 == 0 ? (size_t)rand() % size : size;
        uint8_t *copy = malloc(length + 1);
        int changes = rand() % 5;

        CHECK(copy != NULL);
        memcpy(copy, head, length);
        while (changes-- > 0 && length > 0) {
            /* (where the offsets and counts are, more often than not) */
            copy[(size_t)rand() % (rand() % 3 != 0 && length > 0x110 ? 0x110 : length)] = (uint8_t)rand();
        }
        pieces[round % COOP_PIECE_COUNT].data = copy;
        pieces[round % COOP_PIECE_COUNT].size = length;
        built += build(pieces) != 0;
        free(copy);
    }
    CHECK(built > 0 && built < 20000);
}

static void try_folder(const char *folder) {
    static const int piece_of_digit[7] = {-1, COOP_PIECE_WEAPON, COOP_PIECE_SHIELD, COOP_PIECE_HEAD, COOP_PIECE_BODY, COOP_PIECE_ARMS, COOP_PIECE_LEGS};
    DIR *dir = opendir(folder);
    struct dirent *entry;
    int count = 0;

    CHECK(dir != NULL);
    while ((entry = readdir(dir)) != NULL) {
        CoopPieceFile pieces[COOP_PIECE_COUNT] = {{0}};
        char path[1024];
        FILE *file;
        uint8_t *data;
        size_t size;
        int piece = entry->d_name[0] == 'i' && entry->d_name[1] >= '1' && entry->d_name[1] <= '6' ? piece_of_digit[entry->d_name[1] - '0'] : -1;

        if (piece < 0) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
        file = fopen(path, "rb");
        data = malloc(1 << 20);
        CHECK(file != NULL && data != NULL);
        size = fread(data, 1, 1 << 20, file);
        fclose(file);
        pieces[piece].data = data;
        pieces[piece].size = size;
        if (build(pieces) == 0) {
            printf("%s is refused\n", entry->d_name);
            exit(1);
        }
        free(data);
        count++;
    }
    closedir(dir);
    printf("%d pieces\n", count);
}

/* a weapon's points are found in its file; in one cut short or with other bytes nothing outside is read (the sanitizer's part) */
static void weapon_points(const uint8_t *file, size_t size) {
    CoopPieceFile weapon = {file, size};
    const uint8_t *points = NULL;
    int round;

    CHECK(CoopFigure_WeaponPoints(&weapon, 0, &points) == 4 && points > file && points + 4 * 16 <= file + size);
    CHECK(CoopFigure_WeaponPoints(&weapon, 2, &points) == 0 && CoopFigure_WeaponPoints(&weapon, -1, &points) == 0);
    srand(2);
    for (round = 0; round < 5000; round++) {
        size_t cut = round % 2 == 0 ? (size_t)rand() % size : size;
        uint8_t *copy = malloc(cut + 1);
        uint32_t count, i, sum = 0;
        CHECK(copy != NULL);
        memcpy(copy, file, cut);
        if (round % 2 == 1) {
            copy[(size_t)rand() % 0x200] = (uint8_t)rand();
        }
        weapon = (CoopPieceFile){copy, cut};
        count = CoopFigure_WeaponPoints(&weapon, round % 4 / 2, &points);
        for (i = 0; i < count * 16; i++) {
            sum += points[i];
        }
        CHECK(sum < 0xFFFFFFFFu);
        free(copy);
    }
}

int main(int argc, char **argv) {
    static uint8_t head[PIECE_BYTES];
    CoopPieceFile pieces[COOP_PIECE_COUNT] = {{0}};

    pieces[COOP_PIECE_HEAD].size = make_head(head);
    pieces[COOP_PIECE_HEAD].data = head;
    CHECK(build(pieces) == 2 * (29 + 13)); /* 40 vertices in two blocks that share two, for each part */
    pieces[COOP_PIECE_HEAD].data = NULL;
    CHECK(CoopFigure_Room(pieces) > 0); /* nothing worn: bones alone */
    try_changed(head, pieces[COOP_PIECE_HEAD].size);
    weapon_points(head, pieces[COOP_PIECE_HEAD].size);
    if (argc > 1) {
        try_folder(argv[1]);
    }
    return 0;
}
