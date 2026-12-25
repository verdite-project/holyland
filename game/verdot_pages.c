/* verdot_pages.c: PC-only. See verdot_pages.h. */
#include "verdot_pages.h"

#define SPACE VERDOT_GLYPH_LETTER(' ')
#define MOST_CHOICES_SHOWN 4

static int width_of(unsigned short glyph, const VerdotBox *box) {
    if (glyph & 0xF000) {
        return 0; /* (a colour) */
    }
    return glyph & 0x0800 ? box->half_width : box->full_width;
}

int VerdotPages_Lines(const unsigned short *glyphs, const VerdotBox *box, VerdotLine *lines, int room) {
    int count = 0, at = 0;

    while (count < room) {
        int first = at, width = 0, space = -1;

        while (glyphs[at] != VERDOT_GLYPH_END && glyphs[at] != VERDOT_GLYPH_NEW_LINE) {
            if (glyphs[at] == SPACE) {
                space = at;
            }
            width += width_of(glyphs[at], box);
            if (width > box->width && at > first) {
                break;
            }
            at++;
        }
        lines[count].first = first;
        if (glyphs[at] == VERDOT_GLYPH_END || glyphs[at] == VERDOT_GLYPH_NEW_LINE) {
            lines[count++].count = at - first;
            if (glyphs[at] == VERDOT_GLYPH_END) {
                break;
            }
            at++;
        } else if (space > first) {
            lines[count++].count = space - first;
            at = space + 1;
        } else {
            lines[count++].count = at - first;
        }
    }
    return count;
}

int VerdotPages_ChoicesShown(const VerdotBox *box, int choices) {
    int most = box->lines - 1 < MOST_CHOICES_SHOWN ? box->lines - 1 : MOST_CHOICES_SHOWN;

    return choices < most ? choices : most;
}

int VerdotPages_Before(const unsigned short *glyphs, const VerdotLine *lines, int line_count, const VerdotBox *box, int choices_shown,
                       int *left_at, unsigned short *out, int room) {
    int last = box->lines - choices_shown;
    int before = line_count <= last ? 0 : line_count - last;
    int at = 0, line, i;

    if (choices_shown == 0) {
        before = line_count > 0 ? (line_count - 1) / box->lines * box->lines : 0; /* (a last page of what is left) */
    }
    *left_at = before;
    for (line = 0; line < before || line % box->lines != 0; line++) {
        int count = line < before ? lines[line].count : 0;

        if (at + count + 2 > room) {
            return -1;
        }
        for (i = 0; i < count; i++) {
            out[at++] = glyphs[lines[line].first + i];
        }
        out[at++] = VERDOT_GLYPH_NEW_LINE;
    }
    if (at >= room) {
        return -1;
    }
    out[at] = VERDOT_GLYPH_END;
    return at;
}
