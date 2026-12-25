/* Map objects added by mods and the game's saves (port/include/port/map_additions.h) */
#include "port/map_additions.h"

#include "map/map.h"
#include "map_object/map_object.h"

#define MAP_TAGS 0x80
#define MAP_ENTRY_BYTES 0x100 /* map_entry_flags: a nibble for each of 0x200 objects */
#define ADDED_COUNT_AT 0xFE   /* the bytes of objects 0x1FC to 0x1FF: port/map_file allows fewer (its list's room) */

extern MapSlot map_slots[];
extern u8 map_entry_flags[MAP_TAGS * MAP_ENTRY_BYTES];

/* the map's header, where port/map_file (kObjectsBeforeAt) keeps how many objects it had before any were added */
typedef struct {
    char pad00[0x40];
    u16 object_count;        /* 0x40 */
    char pad42[0x04];
    u16 objects_before;      /* 0x46 0: none were added */
} MapAdditionsHeader;

static int added_count(int map) {
    const MapAdditionsHeader *header = (const MapAdditionsHeader *)map_slots[map].header;

    return header->objects_before != 0 ? header->object_count - header->objects_before : 0;
}

/* the two bytes of the map's entries, NULL for a map the game keeps none for */
static u8 *kept_count(int map) {
    int tag = map_slots[map].tag;

    return tag < MAP_TAGS ? &map_entry_flags[tag * MAP_ENTRY_BYTES + ADDED_COUNT_AT] : NULL;
}

int MapAdditions_IsNew(int map, int index) {
    const u8 *kept = kept_count(map);
    int added = added_count(map);

    if (added == 0 || kept == NULL) {
        return 0;
    }
    return index >= map_object_counts[map] - added + (kept[0] | kept[1] << 8);
}

void MapAdditions_Remember(int map) {
    u8 *kept = kept_count(map);
    int added = added_count(map);

    if (kept != NULL) {
        kept[0] = (u8)added;
        kept[1] = (u8)(added >> 8);
    }
}
