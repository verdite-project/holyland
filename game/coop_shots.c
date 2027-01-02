/* PC-only: see coop_shots.h. */
#include "coop_shots.h"

#include "entity/entity_ai.h"

#define KEPT 64

/* Some effects follow the place they were launched from for as long as they last: it has to stay */
static f32 kept[KEPT][2][4];
static int next_kept;
static int launching;

void CoopShots_Launch(Entity *entity, int magic, const f32 place[3], f32 pitch, f32 heading) {
    f32(*shot)[4] = kept[next_kept];

    next_kept = (next_kept + 1) % KEPT;
    shot[0][0] = place[0];
    shot[0][1] = place[1];
    shot[0][2] = place[2];
    shot[0][3] = 1.0f;
    shot[1][0] = pitch;
    shot[1][1] = heading;
    shot[1][2] = shot[1][3] = 0.0f;
    launching = 1;
    EntityAi_LaunchShot(entity, magic, shot[0], shot[1]);
    launching = 0;
}

int CoopShots_Launching(void) {
    return launching;
}
