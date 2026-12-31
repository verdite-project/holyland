/* What the opening movie's narrator says, line by line, for subtitles (docs/port/DISCS.md, "The opening's voice").
   There are two narrations, the English one (the North American and European discs) and the Japanese one, each eight
   lines spoken at the same moments. The lines are in English here, the Japanese one's a translation; port/text/ has
   them in the other languages. Plain data: any thread, no state. */
#ifndef PORT_OPENING_SUBTITLES_H
#define PORT_OPENING_SUBTITLES_H

#include "port/disc_release.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The line `voice` (DISC_LANGUAGE_ENGLISH or DISC_LANGUAGE_JAPANESE) speaks `seconds` into the movie, in English
   (port_own_text gives it in the language played); NULL between lines, and for a voice there is none of. */
const char *opening_subtitle_at(DiscLanguage voice, double seconds);

#ifdef __cplusplus
}
#endif

#endif
