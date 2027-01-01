/* What the player is doing, as the pointer's reticle shows it (port/ui/reticle_motion.hpp): told by the game once a game
   frame (game/player_action.c), read by whichever thread shows the pictures. */
#ifndef PORT_PLAYER_ACTION_H
#define PORT_PLAYER_ACTION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The schools in the game's order: fifteen spells each, from spell 1 */
typedef enum {
    PORT_SCHOOL_FIRE,
    PORT_SCHOOL_EARTH,
    PORT_SCHOOL_WIND,
    PORT_SCHOOL_WATER,
    PORT_SCHOOL_LIGHT,
    PORT_SCHOOL_DARK,
    PORT_SCHOOL_COUNT,
    PORT_SCHOOL_NONE = PORT_SCHOOL_COUNT /* no spell in hand */
} PortSchool;

/* The counts go round past 255: only that one is another says something */
typedef struct {
    uint8_t frames;    /* goes up with each game frame told */
    uint8_t attacks;   /* and with each attack begun, */
    uint8_t casts;     /* and each spell cast */
    int in_control;    /* the player plays: no scene, conversation or death */
    float power;       /* the power gauge, 0 to 1: an attack is at its strongest at 1 */
    float magic;       /* the magic gauge, 0 to 1: a spell can be cast at 1 */
    PortSchool school; /* of the spell the magic gauge fills for */
    int affordable;    /* there is the MP for it */
    int held;          /* a spell that lasts while its button is held is going */
} PortPlayerAction;

/* (the game's thread) */
void port_player_action_set(PortPlayerAction action);
/* (any thread) nothing, and not in control, until the game has told */
PortPlayerAction port_player_action(void);

#ifdef __cplusplus
}
#endif

#endif
