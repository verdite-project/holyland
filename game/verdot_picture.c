/* verdot_picture.c: PC-only. A mod's pictures on the screen (verdot_picture.h), sent to GS memory a tile at a time each frame, where the HUD's
   frame (gage.tx2) is: the game sends that again before it draws with it (as game/hands_cross.c does). */
#include "common.h"
#include "hud_packet.h"
#include "map/map.h"
#include "port/platform.h"
#include "port/screen_pictures.h"
#include "verdot_film.h"
#include "verdot_picture.h"
#include "verdot_values.h"

#define TILE_TBP 0x3640 /* 32 KB, a page boundary */
#define TILE_W 128
#define TILE_H 64
/* A tile has a texel of its neighbours round it, for the filter */
#define TILE_INNER_W (TILE_W - 2)
#define TILE_INNER_H (TILE_H - 2)
#define TILE_QUADWORDS (HUD_QUADWORDS_IMAGE(TILE_W, TILE_H) + HUD_QUADWORDS_USE + HUD_QUADWORDS_TEXELS + 4)
#define MOST_PIXELS (320 * 224) /* of one picture: a larger one is sent at a half of the HUD's resolution. The packets are a frame's few hundred KB */

extern MapDrawState map_draw_state;
void Widescreen_Mark(int what);

static const char *show_picture(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    PortPicturePlace place;
    const char *problem;

    if (!takes(args, count, "tttiiii")) {
        return "show_picture takes the mod, a name, a file, a place, a height and how much is shown";
    }
    place.across = clamp_int(args[3].number, 0, PORT_SCREEN_PICTURE_WHOLE);
    place.down = clamp_int(args[4].number, 0, PORT_SCREEN_PICTURE_WHOLE);
    place.height = clamp_int(args[5].number, 0, PORT_SCREEN_PICTURE_WHOLE);
    place.part = clamp_int(args[6].number, 0, PORT_SCREEN_PICTURE_WHOLE);
    problem = port_screen_picture_set(args[0].text, args[1].text, args[2].text, &place);
    put_bool(result, problem == NULL);
    return problem;
}

static const char *hide_picture(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes(args, count, "tt")) {
        return "hide_picture takes the mod and a name";
    }
    port_screen_picture_remove(args[0].text, args[1].text);
    return NULL;
}

static const char *show_hud(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes(args, count, "b")) {
        return "show_hud takes whether it is shown";
    }
    port_hud_show(args[0].number != 0);
    return NULL;
}

/* The picture's texels from x - 1, y - 1 on, those outside it the nearest inside; the GS's alpha is 0x80 at most */
static void fill_tile(const PortPlacedPicture *picture, int x, int y, u32 *texels) {
    int row, column;

    for (row = 0; row < TILE_H; row++) {
        const unsigned char *line = picture->rgba + (size_t)clamp_int(y - 1 + row, 0, picture->height - 1) * (size_t)picture->width * 4;

        for (column = 0; column < TILE_W; column++) {
            const unsigned char *from = line + (size_t)clamp_int(x - 1 + column, 0, picture->width - 1) * 4;

            texels[row * TILE_W + column] = (u32)from[0] | (u32)from[1] << 8 | (u32)from[2] << 16 | (u32)((from[3] + 1) / 2) << 24;
        }
    }
}

/* 0: the frame's packets are full */
static int draw_tile(const PortPlacedPicture *picture, int x, int y, HudPlace place) {
    static u32 texels[TILE_W * TILE_H];
    int width = picture->part - x < TILE_INNER_W ? picture->part - x : TILE_INNER_W;
    int height = picture->height - y < TILE_INNER_H ? picture->height - y : TILE_INNER_H;
    HudBox box = {(float)x, (float)y, (float)(x + width), (float)(y + height)};
    HudPacket p;

    if (!HudPacket_Fits(TILE_QUADWORDS)) {
        return 0;
    }
    fill_tile(picture, x, y, texels);
    HudPacket_Begin(&p, TILE_QUADWORDS, place);
    HudPacket_Image(&p, TILE_TBP, TILE_W, TILE_H, texels);
    HudPacket_Register(&p, HUD_GS_TEXFLUSH, 0);
    /* TEX0: TBP0, TBW 2, PSMCT32, TW 7 (128), TH 6 (64), TCC (RGBA), TFX modulate */
    HudPacket_Register(&p, HUD_GS_TEX0_1, (u64)TILE_TBP | (u64)(TILE_W / 64) << 14 | (u64)7 << 26 | (u64)6 << 30 | (u64)1 << 34);
    HudPacket_Register(&p, HUD_GS_TEX1_1, 0x60); /* bilinear up and down */
    HudPacket_Register(&p, HUD_GS_CLAMP_1, 5);   /* clamped both ways */
    HudPacket_Texels(&p, 1.0f, 1.0f, (float)(1 + width), (float)(1 + height), box, hud_rgba(0x80, 0x80, 0x80, 0x80));
    HudPacket_End(&p);
    return 1;
}

static int draw_picture(int at) {
    PortPlacedPicture picture;
    HudPlace place = {0.0f, 0.0f, 1.0f};
    int x, y;

    if (!port_screen_picture_placed(at, HUD_WIDTH, HUD_HEIGHT, &picture)) {
        return 1;
    }
    if (picture.width > MOST_PIXELS / picture.height) {
        place.scale = 2.0f;
        if (!port_screen_picture_placed(at, HUD_WIDTH / 2, HUD_HEIGHT / 2, &picture)) {
            return 1;
        }
    }
    place.x = (float)picture.left * place.scale;
    place.y = (float)picture.top * place.scale;
    for (y = 0; y < picture.height; y += TILE_INNER_H) {
        for (x = 0; x < picture.part; x += TILE_INNER_W) {
            int left = picture.left + x, top = picture.top + y;
            int is_seen = left < HUD_WIDTH && top < HUD_HEIGHT && left + TILE_INNER_W > 0 && top + TILE_INNER_H > 0;

            if (is_seen && !draw_tile(&picture, x, y, place)) {
                return 0;
            }
        }
    }
    return 1;
}

void VerdotPicture_Draw(void) {
    static int told_full;
    int count = port_screen_pictures_count(), at;

    if (count == 0 || (map_draw_state.hud_shown == 0 && !VerdotFilm_IsOn())) { /* (as the mods' texts, verdot_text.c) */
        return;
    }
    Widescreen_Mark(PORT_WIDESCREEN_2D);
    for (at = 0; at < count; at++) {
        if (!draw_picture(at)) {
            if (!told_full) {
                told_full = 1;
                port_event("the mods' pictures are more than a frame can hold: some are not drawn");
            }
            break;
        }
    }
    Widescreen_Mark(PORT_WIDESCREEN_3D);
}

const PortVerdotFunction verdot_picture_functions[] = {
    {"show_picture", show_picture},
    {"hide_picture", hide_picture},
    {"show_hud", show_hud},
    {NULL, NULL},
};
