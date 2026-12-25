/* A mod's words as the pages of the message box (game/verdot_pages.c): lines broken at spaces, new lines and where a word is too
   wide, colours that take no room, the choices shown, and what comes before the last page.

     verdot_pages_test */
#include <stdio.h>
#include <string.h>

#include "../game/verdot_pages.h"

#define ROOM 32

static const VerdotBox box = {40, 4, 8, 3}; /* ten half-width letters a line, three lines */
static int failed;

static void check(const char *what, int ok) {
    failed += !ok;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

/* '\n' a new line, '*' a colour, '#' a full-width letter */
static const unsigned short *coded(const char *text) {
    static unsigned short codes[256];
    int i;

    for (i = 0; text[i] != 0; i++) {
        codes[i] = text[i] == '\n'  ? VERDOT_GLYPH_NEW_LINE
                   : text[i] == '*' ? VERDOT_GLYPH_COLOUR(1)
                   : text[i] == '#' ? 0x0100
                                    : VERDOT_GLYPH_LETTER(text[i]);
    }
    codes[i] = VERDOT_GLYPH_END;
    return codes;
}

/* Whether the text comes out as these lines, joined by '|' */
static int broken_as(const char *text, int room, const char *wanted) {
    VerdotLine lines[ROOM];
    char got[512] = "";
    int count = VerdotPages_Lines(coded(text), &box, lines, room), i;

    for (i = 0; i < count; i++) {
        size_t used = strlen(got);

        snprintf(got + used, sizeof(got) - used, "%s%.*s", i ? "|" : "", lines[i].count, text + lines[i].first);
    }
    if (strcmp(got, wanted) != 0) {
        printf("     \"%s\"\n", got);
    }
    return strcmp(got, wanted) == 0;
}

static void test_lines(void) {
    check("a short text is a line", broken_as("Hello", ROOM, "Hello"));
    check("no text is an empty line", broken_as("", ROOM, ""));
    check("a line exactly full", broken_as("0123456789", ROOM, "0123456789"));
    check("broken at the last space that fits", broken_as("one two three four", ROOM, "one two|three four"));
    check("a space just past a full line", broken_as("0123456789 ab", ROOM, "0123456789|ab"));
    check("new lines, a blank one and one at the end", broken_as("a\n\nb\n", ROOM, "a||b|"));
    check("a word wider than a line", broken_as("0123456789abcdef", ROOM, "0123456789|abcdef"));
    check("full-width letters are wider", broken_as("######", ROOM, "#####|#"));
    check("a colour takes no room", broken_as("*0123456789*", ROOM, "*0123456789*"));
    check("no more lines than there is room for", broken_as("a\nb\nc\nd", 2, "a|b"));
}

static void test_choices(void) {
    VerdotBox tall = {40, 4, 8, 9};

    check("no choices", VerdotPages_ChoicesShown(&box, 0) == 0);
    check("a line is left for the words", VerdotPages_ChoicesShown(&box, 5) == 2);
    check("fewer than there is room for", VerdotPages_ChoicesShown(&box, 1) == 1);
    check("at most four", VerdotPages_ChoicesShown(&tall, 9) == 4);
}

/* The pages before the last: how many lines they end up with (-1: no room), and the first line left */
static int before(const char *text, int choices_shown, int room, int *left_at) {
    static unsigned short out[256];
    VerdotLine lines[ROOM];
    const unsigned short *codes = coded(text);
    int count = VerdotPages_Lines(codes, &box, lines, ROOM), written, i, ends = 0;

    written = VerdotPages_Before(codes, lines, count, &box, choices_shown, left_at, out, room);
    if (written < 0) {
        return -1;
    }
    for (i = 0; i < written; i++) {
        ends += out[i] == VERDOT_GLYPH_NEW_LINE;
    }
    return out[written] == VERDOT_GLYPH_END ? ends : -2;
}

static void test_pages(void) {
    int left = -1;

    check("one page: nothing before it", before("a\nb\nc", 0, 256, &left) == 0 && left == 0);
    check("a fourth line is a page of its own", before("a\nb\nc\nd", 0, 256, &left) == 3 && left == 3);
    check("words and two choices on one page", before("a", 2, 256, &left) == 0 && left == 0);
    check("a line too many goes before, its page filled", before("a\nb", 2, 256, &left) == 3 && left == 1);
    check("five lines and a choice: a page and two lines", before("a\nb\nc\nd\ne", 1, 256, &left) == 3 && left == 3);
    check("no room", before("a\nb\nc\nd", 0, 6, &left) == -1);
    check("just room", before("a\nb\nc\nd", 0, 7, &left) == 3);
}

int main(void) {
    test_lines();
    test_choices();
    test_pages();
    return failed != 0;
}
