/* verdot_creature.c: PC-only. A kind of creature whose mod's script is its mind (verdot_creature.h). */
#include <math.h>

#include "common.h"
#include "entity/entity_ai.h"
#include "entity/entity_ai_choice.h"
#include "entity/entity_ai_handlers.h"
#include "entity/entity_math.h"
#include "model/motion.h"
#include "port/verdot.h"
#include "verdot_creature.h"
#include "verdot_game.h"

#define ENTITIES 0x100        /* places in entity_pool (verdot_game.c's) */
#define ARRIVED 30.0f         /* how near a place it stops, beyond its own radius */
#define FACING 0.08f          /* how near the heading it turns to it counts as facing */
#define MELEE_RECORDS 3       /* EntityParams.melee_attacks */
#define RANGED_RECORDS 3      /* and ranged_attacks */
#define ACTIONS 0x20          /* EntityParams.motion_ids */

extern u32 frame_counter;
extern PlayerData player_state;

/* Each place's order, reset when one of the kind is set up in it */
static VerdotOrder orders[ENTITIES];

static VerdotOrder *order_of(const Entity *entity) {
    int place = Verdot_EnemyPlace(entity);

    return place >= 0 && place < ENTITIES ? &orders[place] : NULL;
}

int VerdotCreature_Is(const Entity *entity) {
    return entity->params != NULL && entity->params->entity_type == VERDOT_CREATURE_TYPE;
}

int VerdotCreature_Give(Entity *entity, const VerdotOrder *order) {
    VerdotOrder *own = order_of(entity);
    int number_wanted = order->kind == VERDOT_ORDER_MELEE    ? MELEE_RECORDS
                        : order->kind == VERDOT_ORDER_RANGED ? RANGED_RECORDS
                        : order->kind == VERDOT_ORDER_ACT    ? ACTIONS
                                                             : 1;

    if (own == NULL || !VerdotCreature_Is(entity) || order->kind < 0 || order->kind >= VERDOT_ORDER_COUNT ||
        order->number < 0 || order->number >= number_wanted) {
        return 0;
    }
    *own = *order;
    return 1;
}

/* An action of the script's (VERDOT_ORDER_ACT, busy as an attack is): the action's motion once, where it stands; then
   it thinks again */
static void act(Entity *entity) {
    VerdotOrder *order = order_of(entity);

    entity->busy_flags |= ENTITY_BUSY_ATTACK;
    switch (entity->action_step) {
    case 0:
        Motion_Start(entity, order != NULL ? order->number : 0, 0, entity->params->motion_blend_frames >> 1, 1);
        if (entity->params->flags & ENTITY_PARAMS_FLAG_MOTION_DOES_NOT_MOVE) { /* (as EntityAi_MeleeAttack) */
            ENTITY_FLAG_BITS(entity)->bits11 = 0;
        } else {
            ENTITY_FLAG_BITS(entity)->bits11 = ENTITY_PARAMS_MOVEMENT_KIND(entity->params) == ENTITY_PARAMS_MOVEMENT_1 ? 2 : 1;
        }
        ENTITY_FLAG_BITS(entity)->bit9 = 0;
        entity->action_step++;
        break;
    default:
        if (ENTITY_FLAG_BITS(entity)->bit34) {
            entity->busy_flags = 0;
            entity->move_command = 0;
            entity->action_timer = 0;
            if (ENTITY_FLAG_BITS(entity)->bit5) {
                entity->ai_state.think(entity, 1);
            } else {
                EntityAi_StartAction(entity, (void (*)(Entity *))entity->ai_state.move, 1);
            }
        }
        break;
    }
}

/* The turn command towards a heading: as EntityAi_TurnCommand's, 0 once it faces it */
static s32 turn_command(const Entity *entity, f32 heading) {
    f32 off = EntityMath_AngleDifference(entity->model->rotation[1], heading);

    if (fabsf(off) <= FACING) {
        return 0;
    }
    return off >= 0.0f ? MOVE_COMMAND_TURN_RIGHT : MOVE_COMMAND_TURN_LEFT;
}

/* The move command of a walk, a run or a turn this frame; an order done becomes standing */
static s32 move_command(Entity *entity, VerdotOrder *order) {
    const f32 *place = order->to_player ? player_state.position : order->place;
    f32 dx = place[0] - entity->model->position[0], dz = place[2] - entity->model->position[2];
    f32 heading = EntityMath_HeadingTo(entity->model->position, (f32 *)place);
    s32 turn = turn_command(entity, heading);

    if (order->kind == VERDOT_ORDER_TURN) {
        if (turn == 0) {
            order->kind = VERDOT_ORDER_STAND;
        }
        return turn;
    }
    if (sqrtf(dx * dx + dz * dz) <= entity->radius + ARRIVED) {
        order->kind = VERDOT_ORDER_STAND;
        return 0;
    }
    if (fabsf(EntityMath_AngleDifference(entity->model->rotation[1], heading)) > 1.0f) {
        return turn; /* (turns where it stands before it sets off) */
    }
    return turn | MOVE_COMMAND_FORWARD | (order->kind == VERDOT_ORDER_RUN ? MOVE_COMMAND_RUN : 0);
}

/* Its think (EntityAi_Update's, each frame it has no action of its own running) */
static void think(Entity *entity, s32 run_now) {
    VerdotOrder *order;
    VerdotOrder done = {VERDOT_ORDER_STAND, 0, {0.0f, 0.0f, 0.0f}, 0};
    int64_t handle;

    if (frame_counter % 10U == entity->spawn_index % 10U) {
        EntityAi_SensePlayer(entity, 1);
    }
    if (entity->busy_flags != 0) {
        return;
    }
    EntityAi_StepState(entity); /* (noticed, was noticed: what the game's music and senses go by) */
    handle = Verdot_EnemyHandle(entity);
    if (handle >= 0) {
        port_verdot_event(PORT_VERDOT_CREATURE_THINK, &handle, 1);
    }
    order = order_of(entity);
    if (order == NULL) {
        order = &done;
    }
    ENTITY_FLAG_BITS(entity)->bits11 = (entity->params->flags & ENTITY_PARAMS_FLAG_MOTION_DOES_NOT_MOVE) ? 0 : 1;
    ENTITY_FLAG_BITS(entity)->bit10 = 0; /* (as EntityAi_ThinkPursue) */
    ENTITY_FLAG_BITS(entity)->bit9 = 0;
    switch (order->kind) {
    case VERDOT_ORDER_MELEE:
    case VERDOT_ORDER_RANGED: {
        int ranged = order->kind == VERDOT_ORDER_RANGED;

        order->kind = VERDOT_ORDER_STAND;
        EntityAi_StartAttack(entity, ranged ? EntityAi_RangedAttack : EntityAi_MeleeAttack, run_now, ranged, order->number);
        return;
    }
    case VERDOT_ORDER_GUARD:
        order->kind = VERDOT_ORDER_STAND;
        EntityAi_StartAction(entity, EntityAi_Guard, run_now);
        return;
    case VERDOT_ORDER_DODGE:
        order->kind = VERDOT_ORDER_STAND;
        EntityAi_StartAction(entity, EntityAi_Dodge, run_now);
        return;
    case VERDOT_ORDER_ACT:
        EntityAi_StartAction(entity, act, run_now);
        order->kind = VERDOT_ORDER_STAND; /* (act read its number as it started) */
        return;
    case VERDOT_ORDER_WALK:
    case VERDOT_ORDER_RUN:
    case VERDOT_ORDER_TURN:
        entity->move_command = move_command(entity, order);
        break;
    default:
        entity->move_command = 0;
        break;
    }
    EntityAi_StartAction(entity, (void (*)(Entity *))entity->ai_state.move, run_now);
}

void VerdotCreature_Init(Entity *entity) {
    VerdotOrder *order = order_of(entity);

    if (order != NULL) {
        order->kind = VERDOT_ORDER_STAND;
        order->to_player = 0;
    }
    EntityAi_InitDefaults(entity);
    entity->ai_state.think = think;
}
