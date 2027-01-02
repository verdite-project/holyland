/* coop_last_boss.h: PC-only. The last boss (enemy/dark_one.c) in a co-op room. Its fight counts the weapon hits it still takes,
   not hit points, and its end has two forms, by the weapon of the last hit. The count is its machine's, as a creature's hit points
   are; the end is every machine's, since each plays the ending. The game's thread. */
#ifndef COOP_LAST_BOSS_H
#define COOP_LAST_BOSS_H

#include "common.h"
#include "entity/entity.h"

int CoopLastBoss_Is(const Entity *entity);
/* The hits it still takes, never below 0 */
int CoopLastBoss_Left(void);

/* A hit of this machine's player: what its damage is told as (with the Moonlight Sword or not) */
int CoopLastBoss_OwnHit(void);
/* A hit another machine told of, on the boss this machine runs */
void CoopLastBoss_TakeHit(Entity *entity, int damage);

/* The motion to tell of it: once it has no hits left, which of its two ends it comes to */
int CoopLastBoss_ToldMotion(const Entity *entity);
/* Another machine runs it: its count there, and the light about it that its own update gives off */
void CoopLastBoss_Show(Entity *entity, int left);
/* It fell there: the game's own update brings it to the same end here */
void CoopLastBoss_Fall(Entity *entity, int motion);

/* DarkOne_Death: whether it ends as by the Moonlight Sword. `in_hand`: that sword is in this player's hand, the answer outside a room */
int Coop_FellToMoonlight(int in_hand);

#endif
