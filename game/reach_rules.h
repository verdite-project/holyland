/* reach_rules.h: PC-only. What counts as in front of the player for Easier Interaction (game/easy_reach.h): the maths
   and the reading of a script's words, apart from the game's state, so that they are unit tested
   (tests/reach_rules_test.c). Heights grow downwards, as the game's do. `view` is a unit vector. */
#ifndef GAME_REACH_RULES_H
#define GAME_REACH_RULES_H

#include <stdint.h>

/* Whether an item `to_item` away from the eyes is in front: to the side no more than 45 degrees, or right at the feet.
   However far down it lies, but not with the view turned up. */
int reach_item_in_front(const float to_item[3], const float view[3]);

/* Whether a thing `to_thing` away is in front: no more than 45 degrees to the side and 60 up or down */
int reach_thing_in_front(const float to_thing[3], const float view[3]);

/* How near the middle of the view it is: the cosine of the angle off it */
float reach_centredness(const float to_thing[3], const float view[3]);

/* Whether the script with this label asks if the item being used is `item` (GameStatus.item_to_use) */
int reach_script_asks_for(const uint32_t *script, int label, int item);

#endif
