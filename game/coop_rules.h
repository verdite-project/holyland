/* coop_rules.h: PC-only. What the rules a co-op room's host chose (PortCoopRules, port/include/port/coop.h) come to in the
   game. No game state and no network. */
#ifndef COOP_RULES_H
#define COOP_RULES_H

#include <stdint.h>

#include "port/coop.h"

/* What a hit of `damage` takes off a creature with `players` of the party on its map. Its hit points stay the game's own, so
   enemies with more health are ones that lose less. What rounding leaves is kept in `carry`, the creature's own, for the next
   hit; 0 when a hit is too light to show yet. */
int CoopRules_Damage(PortCoopEnemyHealth health, int players, int damage, uint16_t *carry);
/* What an enemy's hit of `damage` takes off a player with `players` of the party on its map */
int CoopRules_Hurt(PortCoopEnemyDamage rule, int players, int damage);
uint32_t CoopRules_LongestWaitVblanks(PortCoopLongestWait wait);

#endif
