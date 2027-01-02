/* coop_lying.h: PC-only. The items and the gold lying in the loaded maps, after other players of a co-op room took or left
   some (game/coop.c). On the game's thread. */
#ifndef COOP_LYING_H
#define COOP_LYING_H

/* What lies in the map in this slot made what the shared records (dropped_item_records, map_object_marks,
   map_item_pickup_counts) now say. */
void CoopLying_Refresh(int slot);

#endif
