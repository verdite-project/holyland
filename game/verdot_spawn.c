/* verdot_spawn.c: PC-only (game/verdot_spawn.h). An enemy asked for is marked, and its spawn point moved to where it is wanted. The game keeps
   an enemy loaded, dead or alive, while the player is near its spawn point; so it is brought to life here once it is in that list. */
#include <stddef.h>

#include "common.h"
#include "entity/entity_events.h"
#include "entity/entity_math.h"
#include "map/map.h"
#include "player/player.h"
#include "verdot_spawn.h"
#include "verdot_values.h"

#define MAP_SLOTS 2
#define MAP_ENEMIES 0x80

extern Entity entity_pool[MAP_SLOTS][MAP_ENEMIES]; /* entity/entity_pools.c */
extern Entity *active_entities_head;
extern s32 map_spawn_counts[MAP_SLOTS];
extern int current_map_slot;
extern MapSlot map_slots[MAP_SLOTS];
extern PlayerState player_state;

/* By map slot and row: the map it was asked for in, and 1 more, so 0 is not asked */
static u16 asked[MAP_SLOTS][MAP_ENEMIES];

/* As Entity_UpdateAll has it: it has not come yet, or has died to the end */
static int is_away(const Entity *enemy) {
    return ENTITY_FLAG_BITS(enemy)->bits2 >= 3 || !ENTITY_FLAG_BITS(enemy)->bit1;
}

static int is_loaded(const Entity *enemy) {
    const Entity *each;
    int guard = 0;

    for (each = active_entities_head; each != NULL && guard < MAP_SLOTS * MAP_ENEMIES; each = each->next, guard++) {
        if (each == enemy) {
            return 1;
        }
    }
    return 0;
}

/* It faces the player from there */
static void move_spawn_point(EntitySpawnInfo *info, f32 place[3]) {
    info->spawn_x = place[0];
    info->spawn_y = place[1];
    info->spawn_z = place[2];
    info->spawn_rotation_y = EntityMath_HeadingTo(place, (f32 *)&player_state.position);
}

/* (row in the map's list[, place]): false when it has none of that number, or it is in play already */
static const char *spawn(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const int slot = current_map_slot & 1;
    const int has_place = takes(args, count, "ip");
    Entity *enemy;

    if (!has_place && !takes(args, count, "i")) {
        return "spawn takes an enemy's number in its map, and a place";
    }
    put_bool(result, 0);
    if (!map_slots[slot].loaded || args[0].number < 0 || args[0].number >= map_spawn_counts[slot]) {
        return NULL;
    }
    enemy = &entity_pool[slot][args[0].number];
    if (is_loaded(enemy) && !is_away(enemy)) {
        return NULL;
    }
    if (has_place) {
        f32 place[4] = {0.0f, 0.0f, 0.0f, 1.0f};

        game_place(&args[1], place);
        move_spawn_point(enemy->spawn_info, place);
    }
    asked[slot][args[0].number] = (u16)(map_slots[slot].tag + 1);
    put_bool(result, 1);
    return NULL;
}

void VerdotSpawn_Frame(void) {
    int slot, row;

    for (slot = 0; slot < MAP_SLOTS; slot++) {
        for (row = 0; row < MAP_ENEMIES; row++) {
            Entity *enemy = &entity_pool[slot][row];

            if (asked[slot][row] == 0) {
                continue;
            }
            if (!map_slots[slot].loaded || asked[slot][row] != map_slots[slot].tag + 1 || row >= map_spawn_counts[slot]) {
                asked[slot][row] = 0; /* (the player has left its map) */
            } else if (is_loaded(enemy) && is_away(enemy)) {
                asked[slot][row] = 0;
                enemy->map_record = NULL; /* (the piece of the map it was on: found again below it) */
                EntityEvent_Respawn(enemy);
            }
        }
    }
}

const PortVerdotFunction verdot_spawn_functions[] = {
    {"spawn", spawn},
    {NULL, NULL},
};
