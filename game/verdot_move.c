/* verdot_move.c: PC-only. How mods' scripts change the way the player moves (verdot_move.h). */
#include <math.h>

#include "common.h"
#include "collision/collision.h"
#include "core/game.h"
#include "player/player.h"
#include "verdot_move.h"
#include "verdot_values.h"

#define FRAMES_PER_S 30.0f /* the game's own, whatever is drawn */
#define MOST_PACE 4.0f
#define MOST_SPEED_M_S 30.0f      /* of a push, along each axis */
#define GROUND_KEEPS 0.85f        /* what is left of a push after a frame on the ground; none is lost in the air */
#define LEAST_PUSH 0.5f           /* less than this (a frame) is standing still */
#define HEAD_HEIGHT 230.0f        /* the player's (Player_CollideWithMap) */
#define HEAD_ROOM 10.0f           /* kept free over it */

#define IS_IN_AIR(player) ((s32)((player).status_bits >> 34) & 1)
#define IS_IN_WATER(player) ((s32)((player).status_bits >> 38) & 1)
#define IS_ON_STEP(player) ((s32)((player).status_bits >> 33) & 1)
#define IS_ON_LADDER(player) ((s32)((player).status_bits >> 36) & 1)

extern GameStatus game_status;
extern PlayerState player_state;
extern PlayerState player_previous; /* as the frame before left them: what the frame being reckoned has not yet found out */

void Collision_CastRayAtMap(f32 scale, void *position, void *direction);

static f32 pace = 1.0f;
static struct {
    f32 x, z; /* units a frame, as the player's position */
    f32 up;   /* the same, of a leap that has not begun; 0 none */
} push;

f32 VerdotMove_Pace(void) {
    return pace;
}

/* Whether something is over the head, `rise` or less away from it */
static int is_roof_within(f32 rise) {
    Vector4 head = player_state.position;
    Vector4 up = {0.0f, -1.0f, 0.0f, 0.0f};

    head.y -= HEAD_HEIGHT - HEAD_ROOM;
    Collision_CastRayAtMap(rise + 2.0f * HEAD_ROOM, &head, &up);
    return COLLISION_RESULT->hit != 0;
}

void VerdotMove_Push(void) {
    if (game_status.player_control == 0 || (game_status.update_hold_flags & 1) || player_state.death_timer != 0 || IS_ON_LADDER(player_state)) {
        push.x = push.z = push.up = 0.0f;
        return;
    }
    if (push.up > 0.0f && !IS_ON_STEP(player_state)) {
        player_state.fall_speed = -push.up;
        push.up = 0.0f;
    }
    if (player_state.fall_speed < 0.0f && is_roof_within(-player_state.fall_speed)) {
        player_state.fall_speed = 0.0f;
    }
    player_state.position.x += push.x;
    player_state.position.z += push.z;
    if (!IS_IN_AIR(player_previous) && player_state.fall_speed >= 0.0f) {
        push.x *= GROUND_KEEPS;
        push.z *= GROUND_KEEPS;
        if (fabsf(push.x) + fabsf(push.z) < LEAST_PUSH) {
            push.x = push.z = 0.0f;
        }
    }
}

static const char *player_pace(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, (int64_t)(pace * 100.0f + 0.5f));
    return count == 0 ? NULL : "player_pace takes nothing";
}

/* (percent of the game's own) */
static const char *player_set_pace(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes(args, count, "i")) {
        return "the player's pace is a number";
    }
    pace = (f32)clamp_int(args[0].number, 0, (int)(MOST_PACE * 100.0f)) / 100.0f;
    return NULL;
}

/* A speed in metres a second, y up, in place of what is left of the last push */
static const char *player_push(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    f32 speed[3];
    int i;

    (void)result;
    if (!takes(args, count, "p")) {
        return "push takes a speed";
    }
    game_place(&args[0], speed);
    for (i = 0; i < 3; i++) {
        f32 most = MOST_SPEED_M_S / VERDOT_METRES;

        if (!isfinite(speed[i])) {
            return "push takes a speed that is a number";
        }
        speed[i] = (speed[i] < -most ? -most : speed[i] > most ? most : speed[i]) / FRAMES_PER_S;
    }
    push.x = speed[0];
    push.z = speed[2];
    push.up = speed[1] < 0.0f && !IS_IN_WATER(player_state) ? -speed[1] : 0.0f;
    return NULL;
}

static const char *player_on_ground(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_bool(result, !IS_IN_AIR(player_state) && !IS_IN_WATER(player_state) && player_state.fall_speed >= 0.0f);
    return count == 0 ? NULL : "player_on_ground takes nothing";
}

/* When a game is loaded or begun: the scripts say anew how the player moves */
static const char *player_moves_as_before(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    (void)result;
    pace = 1.0f;
    push.x = push.z = push.up = 0.0f;
    return count == 0 ? NULL : "player_moves_as_before takes nothing";
}

const PortVerdotFunction verdot_move_functions[] = {
    {"player_pace", player_pace}, {"player_set_pace", player_set_pace}, {"player_push", player_push},
    {"player_on_ground", player_on_ground}, {"player_moves_as_before", player_moves_as_before}, {NULL, NULL},
};
