/* coop_fallen.h: PC-only. Co-op: the rules of falling (game/coop.c plays them), as Verdite1's (its docs/COOP_PLAN.md, "Death").
   A player who falls keeps everything and sees through a standing friend's eyes, another's at a press, until that friend is
   out of a fight; then it stands beside them. When everyone is down, the party goes back to the last save.
   No game state and no network. */
#ifndef COOP_FALLEN_H
#define COOP_FALLEN_H

#include <stdint.h>

#define COOP_FALLEN_LEAST_VBLANKS (60 * 3) /* down for at least this long */
#define COOP_CALM_VBLANKS (60 * 4)         /* no hit taken or dealt for this long: out of a fight */

/* Another player of the room, as last heard from, in the room's order */
typedef struct {
    uint64_t peer; /* never 0 */
    int heard;     /* lately; else the rest is old, and it cannot be seen through */
    int down, fighting;
    int map;
    float place[3];
} CoopMember;

/* Whose eyes a player who fell on `map` at `place` sees through: `current`'s while it stands, else the nearest's on that
   map, else the first's; 0: nobody stands */
uint64_t CoopFallen_Watched(const CoopMember *party, int count, uint64_t current, int map, const float place[3]);
/* The one after `current` who stands, round to the first */
uint64_t CoopFallen_Next(const CoopMember *party, int count, uint64_t current);
/* All of them are down. One not heard from lately may be standing: not yet */
int CoopFallen_AllDown(const CoopMember *party, int count);
/* Whether a player down for `down_vblanks` stands up now beside the friend it watches */
int CoopFallen_Returns(uint32_t down_vblanks, uint32_t longest_wait_vblanks, int friend_fighting);

#endif
