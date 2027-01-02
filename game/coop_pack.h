/* coop_pack.h: PC-only. What each player of a co-op room has of its own: a pack, a purse and the shops' stock as its own buying
   left it. What one player finds comes to every other as a copy (Coop_Found, game/coop.h), so that no one can take a thing from
   someone else or use it up. Keys and the story's items are the party's: one count, the same for all.

   Scripts restock the shops as the story goes on, on the one machine that runs them. The room shares a copy of the stock that
   holds those changes, and not what anyone bought or sold. The game's thread. */
#ifndef COOP_PACK_H
#define COOP_PACK_H

#include "common.h"
#include "item/item.h"
#include "port/coop.h"

/* Maps, keys and what the story asks for */
int CoopPack_Partys(int item);

#define COOP_SHOPS 5
/* A guest's in one host's world, kept beside its character */
typedef struct {
    s32 magic;
    s32 gold;
    u8 items[ITEM_COUNT];
    u8 had[ITEM_COUNT];               /* 1: it has had one in this world, and is not given another on coming back */
    u8 stock[COOP_SHOPS][ITEM_COUNT];
    u8 stock_told[COOP_SHOPS][ITEM_COUNT]; /* the room's copy, as it was last seen */
} CoopPack;
void CoopPack_Read(CoopPack *pack);
int CoopPack_Valid(const CoopPack *pack);
void CoopPack_Put(const CoopPack *pack);

/* A room is entered, or its world comes anew, with the game's own counts as this player starts with them */
void CoopPack_Begin(void);
#define COOP_PACK_REGIONS 11
int CoopPack_Regions(PortCoopRegion regions[COOP_PACK_REGIONS]); /* how many were put there */
/* A guest, once the host's world is in the regions: the shops' new stock since it was last here, and one of each thing there
   is one of that the host has and this player has never had */
void CoopPack_CatchUp(void);

/* This machine's changes to the room's copies, before the others' come in, and theirs to the game's own after. `hosting`: the
   host's pack is what newcomers catch up with */
void CoopPack_Tell(int hosting);
void CoopPack_Hear(void);
/* Around a shop's or a smith's screen: what changes in between is this player's buying and selling */
void CoopPack_TradeStarts(void);
void CoopPack_TradeEnds(void);

/* Another player found this: a copy for this one, as far as it can carry it. An item there is no such thing as is refused (0). */
int CoopPack_TakeItem(int item);
int CoopPack_TakeGold(int amount);

#endif
