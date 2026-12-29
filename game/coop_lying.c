/* (coop_lying.h) */
#include "coop_lying.h"

#include <string.h>

#include "common.h"
#include "item/gold.h"
#include "item/item.h"
#include "map/map.h"
#include "map_object/map_object.h"
#include "model/model.h"

extern MapSlot map_slots[];
extern int current_map_slot;
extern MapLoadState map_load_state;
extern ObjectMarkRow map_object_marks[];
extern DroppedItemRecord dropped_item_records[0x80][16];
extern u8 map_item_pickup_counts[0x80][0x40];
extern ItemNode *lying_items, *pickup_item;

/* the game's own lists (map_item.c, gold.c), which are private to their files */
extern ItemNode (*const coop_dropped_items)[16];
extern MapActor (*const coop_gold_piles)[MAP_ACTOR_COUNT];
/* The slot a dropped item or a pile of gold is to take, -1: any free one */
int coop_drop_slot = -1;

s32 MapItem_Drop(s32 map, s32 item, s32 priority, f32 *position, f32 floor_y, f32 *offset, f32 *rotation, f32 *scale,
                 u32 order);
ItemNode *MapItem_Unlink(ItemNode *node);
MapActor *Gold_UnlinkFromList(MapActor *actor);

/* The items lying in a loaded map made what the saved records now say, after another
   player took or dropped some. Each dropped item keeps its record's place among the 16, which is its name to all. */
static void refresh_items(int map) {
    int tag = map_slots[map].tag, i;
    ItemNode *node, *next;

    for (node = lying_items; node != NULL; node = next) {
        next = node->next;
        if (node == pickup_item || (int)ITEM_NODE_BITS(node)->map != map) {
            continue;
        }
        if ((node->record != NULL && (!node->record->used || node->record->item != node->item)) ||
            (node->map_object != NULL && (node->map_object->state_flags & MAP_OBJECT_EMPTIED)) ||
            (node->def != NULL && node->def->required_flag != 0 && map_item_pickup_counts[tag][node->index] >= node->def->required_flag)) {
            MapItem_Unlink(node);
        }
    }
    for (i = 0; i < 16; i++) {
        DroppedItemRecord *record = &dropped_item_records[tag][i], saved = *record;
        const f32 *origin = (const f32 *)&map_load_state.position;
        f32 position[4], rotation[4], scale[4], offset[4] = {0};
        int axis;

        if (!saved.used || coop_dropped_items[map][i].record != NULL) {
            continue;
        }
        position[3] = rotation[3] = scale[3] = 1.0f;
        for (axis = 0; axis < 3; axis++) {
            offset[axis] = map == current_map_slot ? 0.0f : origin[axis];
            position[axis] = saved.position[axis] - offset[axis];
            rotation[axis] = saved.rotation[axis] * 0.0625f;
            scale[axis] = saved.scale[axis] * 0.0625f;
        }
        memset(record, 0, sizeof(*record));
        coop_drop_slot = i;
        if (!MapItem_Drop(map, saved.item, saved.priority, position, position[1], offset, rotation, scale, saved.order)) {
            *record = saved; /* (this machine cannot show it: it stays the others') */
        }
        coop_drop_slot = -1;
    }
}

/* The gold lying in a loaded map made what the map's marks now say, after another player took
   or left some. A pile keeps its mark's place among the 16. */
static void refresh_gold(int map) {
    ObjectMark *marks = map_object_marks[map_slots[map].tag].marks;
    const f32 *origin = (const f32 *)&map_load_state.position;
    s32 i;

    for (i = 0; i < MAP_ACTOR_COUNT; i++) {
        MapActor *actor = &coop_gold_piles[map][i];
        ObjectMark mark = marks[i];
        f32 position[4], rotation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        f32 away[3] = {0.0f, 0.0f, 0.0f};

        if (mark.amount == 0) {
            if ((actor->flags & 1) && actor->step != 2) {
                Gold_UnlinkFromList(actor);
            }
            continue;
        }
        if (actor->flags & 1) {
            continue;
        }
        if (map != current_map_slot) {
            away[0] = origin[0];
            away[1] = origin[1];
            away[2] = origin[2];
        }
        position[0] = mark.x - away[0];
        position[1] = mark.y - away[1];
        position[2] = mark.z - away[2];
        position[3] = 1.0f;
        rotation[1] = mark.radius * 0.0625f;
        coop_drop_slot = i;
        Gold_Drop((Vector4 *)position, (Vector4 *)rotation, map, mark.amount, mark.object_id, FALSE, map != current_map_slot);
        coop_drop_slot = -1;
        marks[i] = mark;
    }
}

void CoopLying_Refresh(int slot) {
    refresh_items(slot);
    refresh_gold(slot);
}
