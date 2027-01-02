/* coop_pack.h: PC-only. The pack a co-op room's players live out of: one pack and one purse, the shops' stock, and what each
   weapon and worn item was worn down, sharpened and trained to, wherever it is, the smith's included. What one finds, buys, sells
   or uses up is so for all. Two who use the last of a thing at one moment both have its effect, and none is left.
   (Who has a piece of it on: coop_gear.h.) The game's thread. */
#ifndef COOP_PACK_H
#define COOP_PACK_H

#include "common.h"
#include "port/coop.h"

#define COOP_PACK_REGIONS 10
void CoopPack_Regions(PortCoopRegion regions[COOP_PACK_REGIONS]);

/* What is in the pack is known to this player: before the regions are shared, and a guest's before its changes go out */
void CoopPack_Note(void);
/* A guest, the host's world in the regions: the keys on the menu's page, and the host's play time, which the smith works by */
void CoopPack_Arrive(void);

/* The host, before its changes go out, in place of CoopPack_Note: no two of what there is one of, which two players may have picked up at once,
   and nothing there is no such thing as */
void CoopPack_HostTells(void);
/* After the others' came in */
void CoopPack_Hear(void);

/* Around a shop's screen: what was bought and sold in between, one line of news for each kind of thing */
void CoopPack_TradeStarts(void);
int CoopPack_TradeEnds(PortCoopNews *news, int most);

#endif
