/* What the opening movie's narrator says, line by line, for subtitles (docs/port/DISCS.md, "The opening's voice").
   There are two narrations, the English one (the North American and European discs) and the Japanese one, each eight
   lines spoken at the same moments. The lines are in English here, the Japanese one's a translation; port/text/ has
   them in the other languages. Plain data: any thread, no state. */
#ifndef PORT_OPENING_SUBTITLES_H
#define PORT_OPENING_SUBTITLES_H

#include <stddef.h>

#include "port/disc_release.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What is on the screen at one moment. Opacities are 0 to 1. */
typedef struct {
    const char *text;   /* the line spoken; NULL between lines */
    float text_opacity; /* a line fades in and out */
    float shade;        /* the darkened foot of the picture behind the lines: there from the first line to the last */
} OpeningSubtitle;

/* What `voice` (DISC_LANGUAGE_ENGLISH or DISC_LANGUAGE_JAPANESE) speaks `seconds` into the movie, in English
   (port_own_text gives it in the language played); all zero outside the narration, and for a voice there is none of. */
OpeningSubtitle opening_subtitle_at(DiscLanguage voice, double seconds);

/* Where a line too long for one row is broken: the offset of the space to break at, near the middle and after
   punctuation where it can be; 0 for a line that fits, or has no space (Japanese). `text` is UTF-8, any language's. */
size_t opening_subtitle_break(const char *text);

#ifdef __cplusplus
}
#endif

#endif
