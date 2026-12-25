/* verdot_creature.h: PC-only. A kind of creature whose mod's script is its mind (content.json's "thinks", port/content.h):
   its kind's entity type is VERDOT_CREATURE_TYPE, a row of the game's table (entity/entity_types.c, patches/) that has
   the set-up below and the update most kinds share (EntityAi_Update). It is hurt, dies, drops and is saved as any kind.

   Each game frame it is free to act (no action of its own running), it senses the player as the game's kinds do, its
   behaviour hears on_think (PORT_VERDOT_CREATURE_THINK), and it does its order: the last the script gave it. Walking,
   running and turning go on until the place is reached or another order comes; the others (an attack, a guard, a dodge,
   an action) are done once, then it stands. A creature of the kind with no behaviour, or none running, stands.

   The game's thread. */
#ifndef KF_VERDOT_CREATURE_H
#define KF_VERDOT_CREATURE_H

#include "entity/entity.h"

#define VERDOT_CREATURE_TYPE 0x5F /* EntityParams.entity_type: the table's last row, inert on the disc */

typedef enum {
    VERDOT_ORDER_STAND,  /* stands where it is */
    VERDOT_ORDER_WALK,   /* to `place`, turning on the way; then stands */
    VERDOT_ORDER_RUN,    /* the same, at twice the speed (action 4) */
    VERDOT_ORDER_TURN,   /* turns in place to face `place`; then stands */
    VERDOT_ORDER_MELEE,  /* the kind's melee attack `number` (0 to 2, chr.prm's): action 20 + number, its hits */
    VERDOT_ORDER_RANGED, /* the kind's ranged attack `number` (0 to 2): action 23 + number, its shots */
    VERDOT_ORDER_GUARD,  /* action 13, guarding as the kind's guard_frames say */
    VERDOT_ORDER_DODGE,  /* action 10 */
    VERDOT_ORDER_ACT,    /* plays action `number` (0 to 31) once, where it stands */
    VERDOT_ORDER_COUNT
} VerdotOrderKind;

typedef struct {
    VerdotOrderKind kind;
    int number;    /* MELEE, RANGED, ACT */
    f32 place[3];  /* WALK, RUN, TURN: in the game's space */
    int to_player; /* WALK, RUN, TURN: the player's place each frame, not `place` */
} VerdotOrder;

/* The set-up of VERDOT_CREATURE_TYPE (entity_type_handlers): the shared one's, with the think below */
void VerdotCreature_Init(Entity *entity);

/* 1 when the entity is one of a kind whose script thinks */
int VerdotCreature_Is(const Entity *entity);

/* Its next order (the scripts' functions, game/verdot_game.c); 0 when it is not one of such a kind or the order is
   not one there is */
int VerdotCreature_Give(Entity *entity, const VerdotOrder *order);

#endif
