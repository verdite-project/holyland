/* The opening movie's voice (docs/port/DISCS.md, "The opening's voice"): English or Japanese whichever disc plays. The
   movies differ only in their sound, which is as long on every disc, so another voice is another disc's sound under the
   picture of the disc played. It is read from a disc the player added (port/disc_list.hpp) each time the opening
   starts; where there is none, or it cannot be read, the disc's own voice plays.

   The player's choice is port_settings.opening_voice (General, Opening Voice, and the first-start setup). While the
   voice is not in the language played, the player menu shows what it says (port_opening_subtitle). */
#ifndef PORT_OPENING_VOICE_H
#define PORT_OPENING_VOICE_H

#include <stdint.h>

#include "port/disc_release.h"
#include "port/opening_subtitles.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The voice of the opening on a disc played in `played`: Japanese on the Japanese disc, English on the others (the
   European disc's five openings have one sound) */
static inline DiscLanguage opening_voice_of(DiscLanguage played) {
    return played == DISC_LANGUAGE_JAPANESE ? DISC_LANGUAGE_JAPANESE : DISC_LANGUAGE_ENGLISH;
}

#ifdef KF4_HAVE_PLAYER_UI
/* (port/audio/sdrdrv.c, on the game's thread, as a movie is set up) The other disc's sound for the movie at movie_lsn,
   as port_mpeg_load_pcm gives it and the caller's to free; NULL when the movie plays its own: it is not the opening,
   the choice is the disc's own voice, or no added disc gives another. */
uint8_t *port_opening_voice_load(uint32_t movie_lsn, uint32_t *pcm_size);
/* (the same, as the movie ends) no more subtitles */
void port_opening_voice_end(void);
/* (any thread) What is spoken now, in the language played; all zero when no narration plays, or the voice is in that
   language */
OpeningSubtitle port_opening_subtitle(void);
#else
static inline uint8_t *port_opening_voice_load(uint32_t movie_lsn, uint32_t *pcm_size) {
    (void)movie_lsn, (void)pcm_size;
    return 0;
}
static inline void port_opening_voice_end(void) {
}
#endif

#ifdef __cplusplus
}
#endif

#endif
