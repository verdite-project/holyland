/* verdot_text.c: PC-only. A mod's lines of text on the picture (verdot_text.h). */
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "hud_packet.h"
#include "map/map.h"
#include "port/platform.h"
#include "port/screen_pictures.h"
#include "verdot_film.h"
#include "verdot_text.h"
#include "verdot_values.h"

#define TEXT_LINES 32
#define TEXT_CHARS 64 /* two are 640 pixels wide at the font's size */
#define TEXT_COLOUR hud_rgba(0x80, 0x78, 0x68, 0x80)

extern MapDrawState map_draw_state;
void Widescreen_Mark(int what);

typedef struct {
    char name[128];  /* "my-mod timer"; "" free */
    char text[TEXT_CHARS + 1];
    int x, y;        /* thousandths of the picture */
} TextLine;

static TextLine text_lines[TEXT_LINES];

static TextLine *line_named(const char *name) {
    int i;

    for (i = 0; i < TEXT_LINES; i++) {
        if (strcmp(text_lines[i].name, name) == 0) {
            return &text_lines[i];
        }
    }
    return NULL;
}

/* The font drawn with has only ASCII: any other letter is one '?' */
static void ascii_of(const char *text, char *out, size_t size) {
    size_t at = 0;

    for (; *text != 0 && at < size - 1; text++) {
        u8 c = (u8)*text;

        if ((c & 0xC0) != 0x80) { /* (not the rest of a letter) */
            out[at++] = c >= ' ' && c < 0x7F ? (char)c : '?';
        }
    }
    out[at] = 0;
}

/* (the mod, its name for the line, the text, where: thousandths across and down); an empty text takes the line away */
static const char *show_text(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    char name[sizeof(text_lines[0].name)];
    TextLine *line;

    (void)result;
    if (!takes(args, count, "tttii")) {
        return "show_text takes the mod, a name, a text and a place";
    }
    if (snprintf(name, sizeof(name), "%s %s", args[0].text, args[1].text) >= (int)sizeof(name)) {
        return "the name of the text is too long";
    }
    line = line_named(name);
    if (args[2].text[0] == 0) {
        if (line != NULL) {
            line->name[0] = 0;
        }
        return NULL;
    }
    if (line == NULL) {
        line = line_named(""); /* (a free one) */
    }
    if (line == NULL) {
        return "there are 32 texts on the picture already";
    }
    memcpy(line->name, name, sizeof(name));
    ascii_of(args[2].text, line->text, sizeof(line->text));
    line->x = clamp_int(args[3].number, 0, 1000);
    line->y = clamp_int(args[4].number, 0, 1000);
    return NULL;
}

static const char *clear_texts(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    (void)result;
    memset(text_lines, 0, sizeof(text_lines));
    port_screen_pictures_clear();
    return count == 0 ? NULL : "clear_texts takes nothing";
}

/* The line's place in the HUD's 640 x 448: its left there is `x` thousandths of what is free beside it, as the middle is at 500 */
static void draw_line(const TextLine *line) {
    int quadwords = HUD_QUADWORDS_FIXED + HUD_QUADWORDS_USE + HUD_QUADWORDS_TEXT((int)strlen(line->text));
    float free_x = HUD_WIDTH - 2 * HUD_MARGIN - hud_text_width(line->text, 1.0f);
    float free_y = HUD_HEIGHT - 2 * HUD_MARGIN - HUD_GLYPH_H;
    HudPlace place = {HUD_MARGIN + free_x * (float)line->x / 1000.0f, HUD_MARGIN + free_y * (float)line->y / 1000.0f, 1.0f};
    HudPacket p;

    if (!HudPacket_Fits(quadwords)) {
        return;
    }
    HudPacket_Begin(&p, quadwords, place);
    HudPacket_UseFont(&p);
    HudPacket_Text(&p, line->text, 0.0f, 0.0f, 1.0f, TEXT_COLOUR);
    HudPacket_End(&p);
}

void VerdotText_Draw(void) {
    int i, queued = 0;

    if (map_draw_state.hud_shown == 0 && !VerdotFilm_IsOn()) { /* (a mod's film hides the HUD, not its own words) */
        return;
    }
    for (i = 0; i < TEXT_LINES; i++) {
        if (text_lines[i].name[0] == 0) {
            continue;
        }
        if (!queued) {
            queued = 1;
            Widescreen_Mark(PORT_WIDESCREEN_2D);
            HudPacket_QueueFont();
        }
        draw_line(&text_lines[i]);
    }
    if (queued) {
        Widescreen_Mark(PORT_WIDESCREEN_3D);
    }
}

const PortVerdotFunction verdot_text_functions[] = {
    {"show_text", show_text},
    {"clear_texts", clear_texts},
    {NULL, NULL},
};
