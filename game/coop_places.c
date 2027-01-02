/* (coop_places.h) */
#include "coop_places.h"

#include <math.h>

#include "map/map.h"
#include "port/teleport.h"

extern MapSlot map_slots[2];
extern int current_map_slot;
extern MapLoadState map_load_state;

int CoopPlace_SlotOfMap(int tag) {
    int slot;

    for (slot = 0; slot < 2; slot++) {
        if (map_slots[slot].loaded && map_slots[slot].tag == tag) {
            return slot;
        }
    }
    return -1;
}

int CoopPlace_MapOnDisc(int tag) {
    int n;

    for (n = 0; n < port_teleport_map_count(); n++) {
        if (port_teleport_map(n) == tag) {
            return 1;
        }
    }
    return 0;
}

static void slot_origin(int slot, f32 origin[3]) {
    const f32 *neighbour = (const f32 *)&map_load_state.position;
    int i;

    for (i = 0; i < 3; i++) {
        origin[i] = slot == current_map_slot ? 0.0f : neighbour[i];
    }
}

void CoopPlace_ToMap(int slot, const f32 world[3], f32 place[3]) {
    f32 origin[3];
    int i;

    slot_origin(slot, origin);
    for (i = 0; i < 3; i++) {
        place[i] = world[i] + origin[i];
    }
}

void CoopPlace_ToWorld(int slot, const f32 place[3], f32 world[3]) {
    f32 origin[3];
    int i;

    slot_origin(slot, origin);
    for (i = 0; i < 3; i++) {
        world[i] = place[i] - origin[i];
    }
}

f32 CoopPlace_Distance(const f32 a[3], const f32 b[3]) {
    f32 x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

    return sqrtf(x * x + y * y + z * z);
}
