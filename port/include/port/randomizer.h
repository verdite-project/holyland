/* The randomizer: a save whose finds are shuffled when it is made (port/randomizer/shuffle.hpp), made in the player menu.
   The list of what was changed is part of the save (and of its quick saves), so a save stays as it
   was made whatever later versions shuffle.

   A find is changed by writing another item's number into the map's file each time the map is loaded; the disc's
   own data and every other save are left alone. Items are seen in maps that have no model of them: all item models are
   read from the disc when a randomized save starts.

   All on the game's thread. */
#ifndef PORT_RANDOMIZER_H
#define PORT_RANDOMIZER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_RANDOMIZER_SEED_SIZE 24 /* with its closing 0 */
#define PORT_RANDOMIZER_BLOCK_SIZE 0x1000
#define PORT_RANDOMIZER_SHOPS 4

typedef struct {
    uint8_t ground, containers, creatures, shops, idol; /* what is shuffled: 0 or 1 */
    uint8_t wands_anywhere;                             /* 0 or 1 */
    uint8_t reward_tenths;                              /* experience and gold: 10 (as on the disc) to 30 */
    char seed[PORT_RANDOMIZER_SEED_SIZE];               /* "": one is rolled */
} PortRandomizerOptions;

/* ---- The menu ---- */
/* Starts a new game with these options from the title screen, kept in save `save` (0 to 2) as soon as the player can move;
   a seed of "" is rolled. 0: no order of the finds was found, and nothing starts. */
int port_randomizer_create(const PortRandomizerOptions *options, int save);
/* Whether the game is where port_randomizer_create can start one */
int port_randomizer_can_create(void);

/* ---- The game (game/randomizer.c), which keeps the block of the game in play: all 0 for a normal one ---- */
/* Each frame of the title screens: whether a game was created and is to start */
int port_randomizer_title(void);
/* and when they are left, for a game or a screen of their own */
void port_randomizer_title_left(void);
/* The save the game begun last is still to be written to, or -1; asked for once */
int port_randomizer_take_save(void);
/* A new game starts: randomized as created, and its block filled in, else normal. `stock`: each shop's item counts;
   `carried`: the player's */
void port_randomizer_new_game(uint8_t block[PORT_RANDOMIZER_BLOCK_SIZE], uint8_t *const stock[PORT_RANDOMIZER_SHOPS],
                              uint8_t *carried);
/* The functions below answer for this block from here on. Cheap when it is the one of before. 0: it is not a whole block of
   ours and not all 0 either, and the game is a normal one */
int port_randomizer_use(const uint8_t block[PORT_RANDOMIZER_BLOCK_SIZE]);
/* NULL: the game is a normal one */
const PortRandomizerOptions *port_randomizer_current(void);
/* A map's file is in memory, not yet looked at by the game: puts its shuffled items in */
void port_randomizer_map_read(int map, uint8_t *file, size_t size);
/* Where the model and texture of item kind `kind` lie, for a map without them; 0: not known, or the game is a normal one */
int port_randomizer_model(int kind, char **model, char **texture);

#ifdef __cplusplus
}
#endif

#endif
