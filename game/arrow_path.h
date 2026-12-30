/* arrow_path.h: PC-only. A player's arrow in flight, for the bow's reticle (game/bow_reticle.c): the maths of the
   arrows' effects (kinds 81 and 82 in effect/fx_kinds.c), apart from the game's state, so that it is unit tested
   (tests/arrow_path_test.c). Heights grow downwards, as the game's do. */
#ifndef GAME_ARROW_PATH_H
#define GAME_ARROW_PATH_H

typedef struct {
    float position[3];
    float velocity[3];  /* a game frame */
    float gravity;      /* added to velocity[1] each frame once it falls */
    int straight_frames; /* it falls after this many frames */
    int frame;          /* frames flown */
} ArrowPath;

/* Flies it `frames` game frames on */
void arrow_path_fly(ArrowPath *path, int frames);

/* Where the way from `from` to `to` first meets an upright cylinder standing at `base` (its height goes up from
   there): 0 at `from` to 1 at `to`, or -1 when it misses. */
float arrow_path_meets_cylinder(const float from[3], const float to[3], const float base[3], float radius,
                                float height);

/* A point of the world on the GS's screen, through the game's world_screen_matrix; 0 when it is behind the camera */
int arrow_path_on_screen(const float world_screen[16], const float point[3], float *x, float *y);

#endif
