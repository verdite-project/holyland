/* content.h: PC-only. The items mods add to the game's own (port/include/port/content.h reads them from the mods).

   The game's 380 items keep their numbers (item/item.h); a mod's get the numbers after them, afresh at each start, so a
   number is never written to a file. The game told an item's kind by its number (150 to 219 the weapons, 220 on what is
   worn): where it did, it asks here now, and for the game's own items the answer is the same.

   A kind is the number the menus have for it, MenuItem.group, which is also its place from PlayerState.weapon on.
   Called by the game's code (in patches/) on the game's thread. */
#ifndef KF_CONTENT_H
#define KF_CONTENT_H

#include "common.h"
#include "model/model.h"
#include "ui/menu.h"
#include "port/mod_save.h"

enum {
    ITEM_KIND_NONE = -1, /* no item has the number */
    ITEM_KIND_WEAPON = 0,
    ITEM_KIND_SHIELD = 2,
    ITEM_KIND_HELM = 3,
    ITEM_KIND_ARMOR = 4,
    ITEM_KIND_GAUNTLET = 5,
    ITEM_KIND_BOOT = 6,
    ITEM_KIND_RING = 7,
    ITEM_KIND_BRACELET = 8,
    ITEM_KIND_AMULET = 9,
    ITEM_KIND_CARRIED = 11,
};

/* ---- What an item is ---------------------------------------------------------------------------------------- */
int Item_Kind(s32 item);        /* ITEM_KIND_ */
int Item_IsWeapon(s32 item);
int Item_IsWorn(s32 item);
int Item_IsEquipment(s32 item); /* a weapon or worn: one of each at most */
s32 Item_Limit(void);           /* one past the last item: ITEM_COUNT with no mods' items */
s32 Item_TextNumber(s32 item);  /* the message that describes it (MSG_ITEM_TEXT_FIRST on) */
s32 Item_SoundNumber(s32 weapon); /* PlayerState.weapon: the weapon whose sounds it makes, itself or the disc's it is like */

/* ---- Lying in a map ------------------------------------------------------------------------------------------ */
/* The model an item lies in the map slot with: the map's own, or for a mod's item (or one of the game's with a mod's
   model) one that is brought there; NULL: there is none */
ItemModelSource *Content_LyingModel(int slot, s32 item);
void Content_ForgetLyingModels(int slot); /* MapItem_ClearMap */

/* ---- The menus' entries ------------------------------------------------------------------------------------- */
void Item_SetUpEntries(void);          /* Menu_Init: the mods' items' entries, as it sets the game's own up */
MenuItem *Item_RowEntry(s32 item);     /* its entry in the ring of its own kind (weapon_entries, common_item_entries...) */
MenuItem *Item_ShortcutEntry(s32 item); /* a carried one's in the shortcuts' ring */

/* ---- A game's progress -------------------------------------------------------------------------------------- */
void Content_NewGame(void);    /* Game_ResetProgress: the mods' items as they begin, and the shops the mods changed */
void Content_TidyCounts(void); /* Game_NormalizeStartState: no more of them than may be carried */
/* A mod's item (ITEM_COUNT on) as a save has it (game/mod_save.c); as it begins, good until the next new game */
PortModItemState Content_Item(s32 item);
void Content_SetItem(s32 item, const PortModItemState *state);
const PortModItemState *Content_NewItem(s32 item);

#endif
