/* coop_body.h: PC-only. The other players of a co-op room as they stand in the world: the figure of
   the Equip screen in what each wears (coop_figure.h), moved as their machines say (coop_pose.h). A body is no Entity of the map's (entity_pool): nothing in the game targets, hits or
   counts it. Its model is made from the disc's files in memory of its own, so it takes no pool block from the map's creatures.
   On the game's thread. */
#ifndef COOP_BODY_H
#define COOP_BODY_H

#include "common.h"
#include "coop_pose.h"

#define COOP_BODIES 3 /* a room of four, less this player */

/* What the figure wears, as PlayerState has it: numbers of weapon_defs and worn_defs */
typedef struct {
    u8 weapon;
    u8 shield;
    u8 head;
    u8 body;
    u8 arms;
    u8 legs;
} CoopWorn;

typedef struct {
    f32 position[3]; /* the feet, in this machine's world */
    f32 heading;     /* radians, as player_state.rotation.y */
    CoopWorn worn;
    u8 act;          /* CoopAct */
    u8 act_count;    /* changes when an act is done again */
    f32 act_frame;   /* of its player's own motion of the weapon; COOP_FRAME_NOT_TOLD */
    f32 look;        /* radians up, as player_state.rotation.x */
    u8 flash;        /* nonzero: drawn red, as a creature just hit is */
} CoopBodyPose;

/* Whether each is a thing worn there ("None" included) */
int CoopWorn_Valid(const CoopWorn *worn);

/* Puts `body` (0 to COOP_BODIES - 1) there for this frame, making its model when what it wears changes. Returns 0 when it
   cannot be shown: a number, act, place or thing worn out of range, or a file not on the disc. */
int CoopBody_Show(int body, const CoopBodyPose *pose);
void CoopBody_Hide(int body);
void CoopBodies_HideAll(void);

/* Each frame, after Entity_UpdateAll: plays the shown bodies' motions and finds the ground they stand on */
void CoopBodies_Update(void);
/* From Entity_DrawAll, in its GS state */
void CoopBodies_Draw(void);

/* A point above the head of a shown body, for its name; 0 when it is not shown or stands on no loaded map */
int CoopBody_NamePoint(int body, f32 point[4]);

#endif
