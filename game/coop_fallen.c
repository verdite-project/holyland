/* (coop_fallen.h) */
#include "coop_fallen.h"

#include <stddef.h>

static int stands(const CoopMember *member) {
    return member->heard && !member->down;
}

static float distance_squared(const float a[3], const float b[3]) {
    float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

    return x * x + y * y + z * z;
}

uint64_t CoopFallen_Watched(const CoopMember *party, int count, uint64_t current, int map, const float place[3]) {
    const CoopMember *nearest = NULL;
    int i;

    for (i = 0; i < count; i++) {
        if (party[i].peer == current && stands(&party[i])) {
            return current;
        }
    }
    for (i = 0; i < count; i++) {
        if (stands(&party[i]) && party[i].map == map &&
            (nearest == NULL || distance_squared(party[i].place, place) < distance_squared(nearest->place, place))) {
            nearest = &party[i];
        }
    }
    return nearest != NULL ? nearest->peer : CoopFallen_Next(party, count, 0);
}

uint64_t CoopFallen_Next(const CoopMember *party, int count, uint64_t current) {
    int first = 0, i;

    for (i = 0; i < count; i++) {
        if (party[i].peer == current) {
            first = i + 1;
        }
    }
    for (i = 0; i < count; i++) {
        const CoopMember *member = &party[(first + i) % count];

        if (stands(member)) {
            return member->peer;
        }
    }
    return 0;
}

int CoopFallen_AllDown(const CoopMember *party, int count) {
    int i;

    for (i = 0; i < count; i++) {
        if (!party[i].heard || !party[i].down) {
            return 0;
        }
    }
    return 1;
}

int CoopFallen_Returns(uint32_t down_vblanks, uint32_t longest_wait_vblanks, int friend_fighting) {
    return down_vblanks >= COOP_FALLEN_LEAST_VBLANKS && (!friend_fighting || down_vblanks >= longest_wait_vblanks);
}
