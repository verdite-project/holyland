/* verdot_pages.h: PC-only. A mod's words laid out as the pages of the game's message box (ui/message.c): the codes of the game's font
   broken into lines at spaces, the lines into pages, and choices on the last page under the end of the words. Nothing of the game
   is read here (tests/verdot_pages_test.c). Any thread. */
#ifndef KF_VERDOT_PAGES_H
#define KF_VERDOT_PAGES_H

#define VERDOT_GLYPH_END 0xFFFF
#define VERDOT_GLYPH_NEW_LINE 0x8000
#define VERDOT_GLYPH_COLOUR(colour) (0x4000 | (colour) << 8) /* ui/message.c's text_colours */
#define VERDOT_GLYPH_LETTER(ascii) (0x0800 + (ascii) - ' ')   /* a half-width letter */

/* The room of a box: a font's metrics as the disc played has them */
typedef struct {
    int width;                  /* of a line, in pixels */
    int half_width, full_width; /* of a half-width letter and of any other */
    int lines;                  /* on a page */
} VerdotBox;

typedef struct {
    int first, count; /* its codes, without the space or new line it was broken at */
} VerdotLine;

/* The lines of `glyphs` (ended by VERDOT_GLYPH_END), at most `room`: broken at new lines, and at spaces so that none is wider than the
   box; a word too wide for a line is broken where the line is full. How many. */
int VerdotPages_Lines(const unsigned short *glyphs, const VerdotBox *box, VerdotLine *lines, int room);

/* How many of `choices` the last page shows at once */
int VerdotPages_ChoicesShown(const VerdotBox *box, int choices);

/* The codes of the pages of the words before the last, a new line after each line, blank ones filling the last of them; the words not in
   them, at most a page less the choices shown, are on the last page: *left_at is the first such line. The codes written to `out` (at
   most room - 1, then an end), -1: no room. */
int VerdotPages_Before(const unsigned short *glyphs, const VerdotLine *lines, int line_count, const VerdotBox *box, int choices_shown,
                       int *left_at, unsigned short *out, int room);

#endif
