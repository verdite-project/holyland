/* PC-only: see coop_last_boss.h. */
#include "coop_last_boss.h"

#include "entity/entity_events.h"
#include "player/player.h"
#include "port/coop.h"

#define ENTITY_TYPE_LAST_BOSS 99 /* (player/attack.c's) */
#define MOONLIGHT_SWORD 0x2E     /* PlayerState.weapon (enemy/dark_one.c) */
#define LAST_BOSS_HITS 3         /* Shot_ClearAll */
#define HIT_EFFECT 0x13D
#define MOTION_FALLS 16          /* its ends: enemy/dark_one.c */
#define MOTION_FADES 0

enum { HIT_PLAIN = 1, HIT_MOONLIGHT = 2 };

extern PlayerState player_state;
extern s32 dark_one_hits_left;
extern u32 frame_counter;
int Sound_PlayMapAtRange(u8, u8, float *, float);

static int moonlight; /* the last hit on it was the Moonlight Sword's */

int CoopLastBoss_Is(const Entity *entity) {
    return entity->spawn_info->type_id == ENTITY_TYPE_LAST_BOSS;
}

int CoopLastBoss_Left(void) {
    return dark_one_hits_left > 0 ? dark_one_hits_left : 0;
}

int CoopLastBoss_OwnHit(void) {
    moonlight = player_state.weapon == MOONLIGHT_SWORD;
    return moonlight ? HIT_MOONLIGHT : HIT_PLAIN;
}

void CoopLastBoss_TakeHit(Entity *entity, int damage) {
    moonlight = damage == HIT_MOONLIGHT;
    dark_one_hits_left = CoopLastBoss_Left() > 0 ? dark_one_hits_left - 1 : 0;
    entity->flags |= ENTITY_FLAG_HIT_BY_PLAYER; /* DarkOne_Think goes on from there */
}

int CoopLastBoss_ToldMotion(const Entity *entity) {
    if (CoopLastBoss_Left() > 0) {
        return (u8)entity->animation_index;
    }
    return moonlight ? MOTION_FADES : MOTION_FALLS;
}

/* DarkOne_Think's, by the hits left */
static int light_about_it(const Entity *entity) {
    switch (dark_one_hits_left) {
    case 3:
        return entity->params->pitch_limit_deg;
    case 2:
        return entity->params->yaw_limit_deg;
    default:
        return (s16)entity->params->action_frames;
    }
}

void CoopLastBoss_Show(Entity *entity, int left) {
    const int before = entity->ai_state.step_index; /* (the count as DarkOne_Think last saw it) */

    dark_one_hits_left = left < LAST_BOSS_HITS ? left : LAST_BOSS_HITS;
    if (frame_counter % 3U == 0) {
        EntityEvent_StartEffectAtPoint((char **)entity, light_about_it(entity), 0xFF, entity->model->rotation);
    }
    if (dark_one_hits_left < before) {
        EntityEvent_StartEffectAtPoint((char **)entity, HIT_EFFECT, 0xFF, entity->model->rotation);
        EntityEvent_StartCue(entity, entity->params->near_distance, entity->params->far_distance, 0);
        Sound_PlayMapAtRange((u8)entity->params->type_param_0, (u8)entity->params->type_param_1, entity->model->position,
                             entity->params->sound_id);
    }
    entity->ai_state.step_index = dark_one_hits_left;
    entity->flags &= ~(u64)ENTITY_FLAG_HIT_BY_PLAYER; /* (its own machine was told) */
}

void CoopLastBoss_Fall(Entity *entity, int motion) {
    moonlight = motion == MOTION_FADES;
    dark_one_hits_left = 0;
    entity->flags |= ENTITY_FLAG_HIT_BY_PLAYER;
}

int Coop_FellToMoonlight(int in_hand) {
    return port_coop_stage() == PORT_COOP_STAGE_PLAYING ? moonlight : in_hand;
}
