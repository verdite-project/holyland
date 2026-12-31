/* When a movie's pictures are shown, on a screen of 60 vblanks a second (src/game/gfx/movie.c, Movie_VblankHandler).
   The North American and Japanese movies have 30 pictures a second, two vblanks each, as the game's player shows them;
   the European ones have 25, which a European PS2 showed two vblanks each at 50 a second. Here they get two or three
   (2, 3, 3, 2, 2, ...), so they keep step with their sound. */
#ifndef PORT_MOVIE_PACE_H
#define PORT_MOVIE_PACE_H

#include <stdint.h>

/* The player's own pace: a picture every two vblanks */
#define MOVIE_FULL_PACE 30

/* A picture is sent in two halves, one a vblank: a field each, or (`whole`, the port's whole frames) all of it with the
   first half. At the full pace the first goes at every first field, as on the PS2; a slower movie's picture waits for
   its time, and a whole one may then start at either field. */

/* Whether picture number `picture` (0 the first) has its time at the vblank `vblanks` after the movie's start */
static inline int movie_picture_due(uint32_t vblanks, uint32_t picture, int pictures_per_second) {
    return (uint64_t)vblanks * (uint32_t)pictures_per_second >= (uint64_t)picture * 60;
}

/* Whether the next picture, number `picture`, starts at this vblank */
static inline int movie_picture_starts(int first_field, int whole, uint32_t vblanks, uint32_t picture,
                                       int pictures_per_second) {
    if (pictures_per_second >= MOVIE_FULL_PACE) {
        return first_field;
    }
    return (first_field || whole) && movie_picture_due(vblanks, picture, pictures_per_second);
}

/* Whether the second half of the picture started goes at this vblank */
static inline int movie_picture_ends(int first_field, int whole, int pictures_per_second) {
    return !first_field || (whole && pictures_per_second < MOVIE_FULL_PACE);
}

#endif
