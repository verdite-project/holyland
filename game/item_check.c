/* item_check.c: PC-only, developers' builds. See item_check.h. */
#include "item_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "entity/entity.h"
#include "item/item.h"
#include "map/map.h"
#include "map_object/map_object.h"
#include "model/model.h"

#define SETTLE_VBLANKS 240 /* after the map's start: its script has set it up */
#define KIND_BOX 3
#define KIND_CHEST 4
#define KIND_CONTAINER 21
#define NO_ITEM 0xFFFF

ItemNode *MapItem_PutOutForObject(int map, int item, void *position, void *rotation, void *scale, void *object);
ItemNode *MapItem_Unlink(ItemNode *node);

extern int current_map_slot;
extern MapSlot map_slots[2];
extern MapSlotMemory map_slot_memory[2];
extern MapObject map_slot_objects[][0x200];
extern s32 map_object_counts[2];
extern s32 map_fixed_item_counts[2];
extern MapItemDef *map_item_defs[2];
extern u8 item_counts[], trade_stock_1[], trade_stock_2[], trade_stock_3[], trade_stock_4[];

static FILE *out;
static int slot;

static long offset_of(const void *number) {
    return (long)((const char *)number - map_slot_memory[slot].file_base);
}

static int lays(int item) {
    static Vector4 at = {0.0f, 0.0f, 0.0f, 1.0f}, size = {1.0f, 1.0f, 1.0f, 1.0f};
    static char holder; /* stands for the map object */
    ItemNode *node = MapItem_PutOutForObject(slot, item, &at, &at, &size, &holder);
    int good = node != NULL && node->item == item && node->model->texture_data != 0;

    if (node != NULL) {
        MapItem_Unlink(node);
        node->map_object = 0;
    }
    return good;
}

static void check(void) {
    u8 *const owners[] = {item_counts, trade_stock_1, trade_stock_2, trade_stock_3, trade_stock_4};
    const MapSlotUnk08 *header = (const MapSlotUnk08 *)map_slots[slot].header;
    const EntitySpawnInfo *spawns = (const EntitySpawnInfo *)((const char *)map_slots[slot].origins + 0x200 +
                                                              header->object_count * sizeof(MapObjectUnk08));
    int i;

    for (i = 0; i < 5; i++) {
        memset(owners[i], 0, 380);
    }
    for (i = 0; i < map_fixed_item_counts[slot]; i++) {
        const MapItemDef *def = &map_item_defs[slot][i];

        fprintf(out, "I %lx %d %d\n", offset_of(&def->item), def->item, lays(def->item));
    }
    for (i = 0; i < map_object_counts[slot]; i++) {
        const MapObject *object = &map_slot_objects[slot][i];

        if (object->definition != NULL && object->source != NULL &&
            (object->definition->kind == KIND_BOX || object->definition->kind == KIND_CHEST || object->definition->kind == KIND_CONTAINER)) {
            const MapObjectUnk08Words *words = (const MapObjectUnk08Words *)object->source;

            if (words->kind_param_0 > 0) {
                fprintf(out, "O %lx %d %d\n", offset_of(&words->kind_param_0), words->kind_param_0, lays(words->kind_param_0));
            }
        }
    }
    for (i = 0; i < header->spawn_count; i++) {
        const u16 *item = (const u16 *)((const char *)&spawns[i] + 0x38); /* (the spawn's own item: make_world_data.py) */

        if (*item != 0 && *item != NO_ITEM) {
            fprintf(out, "S %lx %d %d\n", offset_of(item), *item, lays(*item));
        }
    }
}

void ItemCheck_Vblank(void) {
    static int vblanks;
    const char *path = getenv("KF4_ITEM_CHECK");
    const char *map = getenv("KF4_WORLD_SURVEY_MAP");

    if (path == NULL || map == NULL || map_slots[current_map_slot].loaded == 0 || map_slots[current_map_slot].tag != atoi(map)) {
        vblanks = 0;
        return;
    }
    if (++vblanks < SETTLE_VBLANKS) {
        return;
    }
    out = fopen(path, "w");
    if (out == NULL) {
        fprintf(stderr, "item check: cannot write %s\n", path);
        exit(1);
    }
    slot = current_map_slot;
    check();
    if (fclose(out) != 0) {
        fprintf(stderr, "item check: %s is not whole\n", path);
        exit(1);
    }
    _Exit(0);
}
