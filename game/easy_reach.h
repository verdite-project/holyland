/* easy_reach.h: PC-only. Easier Interaction (port_easy_reach(), settings.json's mods.easy_reach, off by default): picking
   an item up, and using an item on what takes it, without aiming right at it.

   The game's own search (Interact_FindTarget) always goes first. What it finds is never changed: this only answers
   where the game would do nothing, or say "Nothing happened". */
#ifndef GAME_EASY_REACH_H
#define GAME_EASY_REACH_H

#include "model/model.h"

/* Whether this frame's press of the action button may pick up an item the game's search passes over: the button was
   pressed, and not to run. Interact_FindTarget asks it once, before its search. */
int EasyReach_Begin(void);

/* Offers an item the search passed over; the nearest one in front of the player with nothing in between is kept */
void EasyReach_OfferItem(ItemNode *node);

/* The item to pick up, once the search is over: NULL when the game found something that answers the press itself */
ItemNode *EasyReach_TakeItem(void);

/* Before the item is used (Player_UseItem): when what the player faces takes no items, faces him
   (view_ray_status.current) to the nearest thing to the middle of the view that does take one, if it may want this */
void EasyReach_FaceTaker(int item);

#endif
