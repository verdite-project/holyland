#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "common.h"
#include "coop_body.h"
#include "port/platform.h"
#include "player/player.h"
extern PlayerState player_state;
extern u32 frame_counter;
void Coop_AfterCreatures(void) {
    static int on = -1;
    int i;
    if (on < 0) on = getenv("KF4_COOP_SHOW") != NULL ? atoi(getenv("KF4_COOP_SHOW")) : 0;
    { static int n; if (n++ < 2) port_event("COOPTEST on %d", on); }
    if (!on) return;
    for (i = 0; i < 3; i++) {
        CoopBodyPose p = {{0}};
        f32 h = player_state.rotation.y;
        f32 side = (f32)(i - 1) * 150.0f;
        p.position[0] = player_state.position.x + sinf(h) * 420.0f + cosf(h) * side;
        p.position[1] = player_state.position.y;
        p.position[2] = player_state.position.z + cosf(h) * 420.0f - sinf(h) * side;
        p.heading = fmodf(h + 3.14159f + (f32)(i - 1) * 0.7f, 6.28318f);
        { static const u8 w[4][6] = {{0,0,30,55,80,105},{3,2,32,57,82,107},{9,5,36,61,86,111},{20,0,42,67,92,117}}; memcpy(&p.worn, w[(i + (getenv("KF4_COOP_GEAR") ? atoi(getenv("KF4_COOP_GEAR")) : 0)) % 4], 6); }
        p.act = (u8)((frame_counter / 60 + (u32)i * 3) % COOP_ACT_COUNT);
        p.act_count = (u8)(frame_counter / 60);
        CoopBody_Show(i, &p);
    }
    CoopBodies_Update();
}
