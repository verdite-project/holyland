/* verdot_talk.c: PC-only. A mod's words and choices in the game's message box (verdot_talk.h). */
#include <string.h>

#include "common.h"
#include "core/game.h"
#include "input/pad.h"
#include "port/own_text.h"
#include "ui/message.h"
#include "verdot_pages.h"
#include "verdot_talk.h"
#include "verdot_values.h"

#define TALK_FONT 0
#define TALK_GLYPH_FRAMES 1    /* frames a letter, as the game's own talk */
#define TALK_HOLD 0x87F        /* GameStatus.update_hold_flags while an item is picked up (MapItem_PickupAim) */
#define TALK_WORDS 4096        /* codes of the words, */
#define TALK_LINES 512         /* their lines, */
#define TALK_CHOICE 128        /* and the codes of a choice, at most */
#define COLOUR_PLAIN VERDOT_GLYPH_COLOUR(0)
#define COLOUR_CHOSEN VERDOT_GLYPH_COLOUR(7)
#define COLOUR_OTHER VERDOT_GLYPH_COLOUR(9)

extern GameStatus game_status;
extern PadState pad_state;
extern u16 action_button, forward_button, back_button;
void Player_StopWalking(void);
const char *Quick_WhyNotInPlay(void);

static struct {
    int open;    /* the box is this talk's */
    int count;   /* of choices */
    int shown;   /* at once */
    int first;   /* of those shown */
    int chosen;
    int answer;  /* once one is taken; -1 */
    u16 words[TALK_WORDS]; /* the last page's words, a new line after each line */
    u16 choices[VERDOT_TALK_CHOICES][TALK_CHOICE];
} talk;

static u16 pages[TALK_WORDS + TALK_LINES * 2]; /* the pages before the last, then the last */

/* A text as codes of the disc's font; a new line stays one */
static int glyphs_of(const char *text, size_t length, u16 *out, int room) {
    int at = 0;

    while (length > 0 && at < room - 1) {
        char piece[256];
        size_t line = 0;

        while (line < length && text[line] != '\n' && line < sizeof(piece) - 1) {
            line++;
        }
        while (line < length && line > 1 && ((u8)text[line] & 0xC0) == 0x80) {
            line--; /* (not in the middle of a letter) */
        }
        memcpy(piece, text, line);
        piece[line] = 0;
        if (line > 0) {
            at += port_own_glyphs(piece, out + at, room - at);
        }
        text += line;
        length -= line;
        if (length > 0 && *text == '\n' && at < room - 1) {
            out[at++] = VERDOT_GLYPH_NEW_LINE;
            text++;
            length--;
        }
    }
    out[at] = VERDOT_GLYPH_END;
    return at;
}

/* The last page: the end of the words, and the choices shown, the one chosen marked */
static void last_page(u16 *out, int room) {
    int at = 0, i, n;

    for (i = 0; talk.words[i] != VERDOT_GLYPH_END && at < room - 1; i++) {
        out[at++] = talk.words[i];
    }
    for (n = talk.first; n < talk.first + talk.shown; n++) {
        const u16 *choice = talk.choices[n];
        int more = (n == talk.first && n > 0) || (n == talk.first + talk.shown - 1 && n + 1 < talk.count);

        if (at + TALK_CHOICE + 8 > room) {
            break;
        }
        out[at++] = n == talk.chosen ? COLOUR_CHOSEN : COLOUR_OTHER;
        out[at++] = VERDOT_GLYPH_LETTER(n == talk.chosen ? '>' : more ? '-' : ' ');
        out[at++] = VERDOT_GLYPH_LETTER(' ');
        for (i = 0; choice[i] != VERDOT_GLYPH_END; i++) {
            out[at++] = choice[i];
        }
        out[at++] = COLOUR_PLAIN;
        if (n + 1 < talk.first + talk.shown) {
            out[at++] = VERDOT_GLYPH_NEW_LINE;
        }
    }
    out[at] = VERDOT_GLYPH_END;
}

/* The choices of a text with one on each line, each cut to a line of the box */
static void read_choices(const char *text, const VerdotBox *box) {
    VerdotBox narrower = *box;

    narrower.width -= 2 * box->half_width; /* (the mark) */
    talk.count = 0;
    while (*text != 0 && talk.count < VERDOT_TALK_CHOICES) {
        size_t length = strcspn(text, "\n");
        u16 *choice = talk.choices[talk.count++];
        VerdotLine line;

        glyphs_of(text, length, choice, TALK_CHOICE);
        VerdotPages_Lines(choice, &narrower, &line, 1);
        choice[line.count] = VERDOT_GLYPH_END;
        text += length + (text[length] == '\n');
    }
}

/* Opens the box: (words, choices with one on each line, "" none). False: the player is not in play, or the box is in use */
static const char *talk_open(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    static u16 words[TALK_WORDS];
    static VerdotLine lines[TALK_LINES];
    VerdotBox box;
    int line_count, before, left_at = 0, i, at = 0;

    if (!takes(args, count, "tt")) {
        return "talk_open takes the words and the choices";
    }
    put_bool(result, 0);
    if (talk.open || Quick_WhyNotInPlay() != NULL || game_status.update_hold_flags != 0) {
        return NULL;
    }
    Message_GetBoxRoom(TALK_FONT, &box.width, &box.half_width, &box.full_width, &box.lines);
    memset(&talk, 0, sizeof(talk));
    talk.answer = -1;
    glyphs_of(args[0].text, strlen(args[0].text), words, TALK_WORDS);
    read_choices(args[1].text, &box);
    talk.shown = VerdotPages_ChoicesShown(&box, talk.count);
    line_count = VerdotPages_Lines(words, &box, lines, TALK_LINES);
    before = VerdotPages_Before(words, lines, line_count, &box, talk.shown, &left_at, pages, (int)(sizeof(pages) / sizeof(pages[0])));
    if (before < 0) {
        return "the words are too long for the message box";
    }
    for (; left_at < line_count; left_at++) {
        for (i = 0; i < lines[left_at].count && at < TALK_WORDS - 2; i++) {
            talk.words[at++] = words[lines[left_at].first + i];
        }
        if ((left_at + 1 < line_count || talk.count > 0) && at < TALK_WORDS - 1) {
            talk.words[at++] = VERDOT_GLYPH_NEW_LINE;
        }
    }
    talk.words[at] = VERDOT_GLYPH_END;
    last_page(pages + before, (int)(sizeof(pages) / sizeof(pages[0])) - before);
    if (!Message_OpenBoxGlyphs(TALK_FONT, TALK_GLYPH_FRAMES, pages)) {
        return NULL;
    }
    talk.open = 1;
    game_status.update_hold_flags = TALK_HOLD;
    Player_StopWalking();
    put_bool(result, 1);
    return NULL;
}

/* Up and down between the choices, around the ends; the page put again when it changed */
static void choose(u16 pressed) {
    static u16 page[TALK_WORDS + VERDOT_TALK_CHOICES * TALK_CHOICE];
    int by = (pressed & (PAD_DOWN | back_button) ? 1 : 0) - (pressed & (PAD_UP | forward_button) ? 1 : 0);

    if (by == 0 || talk.count == 0) {
        return;
    }
    talk.chosen = (talk.chosen + by + talk.count) % talk.count;
    if (talk.chosen < talk.first) {
        talk.first = talk.chosen;
    } else if (talk.chosen >= talk.first + talk.shown) {
        talk.first = talk.chosen - talk.shown + 1;
    }
    last_page(page, (int)(sizeof(page) / sizeof(page[0])));
    Message_ReplaceLastPage(page);
}

int VerdotTalk_Frame(void) {
    u16 pressed = pad_state.pressed;
    int64_t answer;

    if (!talk.open) {
        return 0;
    }
    if (Message_IsBoxOpen()) {
        if (Message_IsBoxClosing()) { /* (the use button, just taken by the box or in the frames since) */
            talk.answer = talk.count > 0 && talk.chosen >= 0 ? talk.chosen : -1;
        } else if (Message_IsLastPageShown()) {
            if ((pressed & PAD_CIRCLE) && !(action_button & PAD_CIRCLE) && talk.count > 0) {
                talk.chosen = -1;
                Message_CloseBoxSlowly();
            } else {
                choose(pressed);
            }
        }
        return 1;
    }
    talk.open = 0;
    if (game_status.update_hold_flags == TALK_HOLD) {
        game_status.update_hold_flags = 0;
    }
    answer = talk.answer;
    port_verdot_event(PORT_VERDOT_TALK_ANSWERED, &answer, 1);
    return 1;
}

const PortVerdotFunction verdot_talk_functions[] = {
    {"talk_open", talk_open},
    {NULL, NULL},
};
