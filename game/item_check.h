/* item_check.h: PC-only, developers' builds. Whether the game can hand out what each map holds: KF4_ITEM_CHECK=FILE has it
   put out every chest's, container's and creature's item and lay every ground item of the map KF4_WORLD_SURVEY_MAP names,
   for a player who has nothing, writes a line for each to FILE, and ends the program. tools/randomizer/check_items.py runs
   it over every map of a randomized game and compares it with the save's list.

     I offset item laid     a ground item: where in the map file its number is, the item, 1 when it has a model to lie with
     O offset item laid     a chest's or container's
     S offset item laid     a creature's */
#ifndef ITEM_CHECK_H
#define ITEM_CHECK_H

/* (each vblank, the game's thread) does the check once the player stands on the map asked for */
void ItemCheck_Vblank(void);

#endif
