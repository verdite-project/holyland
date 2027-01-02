/* coop_friend_shots.h: PC-only. The spells and arrows of a co-op room's other players, to be seen and heard: the same effects as on
   the machine of who cast them, begun where its figure stands here. They hurt nothing and no one: what a friend's shot does to
   a creature its own machine tells, and friends do not hit each other. They still end on what they meet. The game's thread. */
#ifndef COOP_FRIEND_SHOTS_H
#define COOP_FRIEND_SHOTS_H

#include "common.h"
#include "effect/effect.h"

#define COOP_FRIENDS 3 /* a room of four, less this player; each by its number in port_coop_player */

typedef struct {
    int magic;       /* the magic table's row */
    int strength;    /* an arrow's: how far its bow was drawn, to 5000 */
    f32 place[3];    /* in this machine's world */
    f32 pitch, heading;
} CoopFriendShot;

/* Each frame a friend is shown: where it stands, how it looks and the weapon in its hand, which its spells follow. `peer`: who it
   is; another than before, and what was under way is gone */
void CoopFriendShots_Follow(int friend, u64 peer, const f32 place[3], f32 pitch, f32 heading, int weapon);
/* One it cast: nothing for a magic no player has, or too far from where it stands. 1: launched */
int CoopFriendShots_Launch(int friend, const CoopFriendShot *shot);
/* It is not shown any more */
void CoopFriendShots_End(int friend);
void CoopFriendShots_EndAll(void);

/* ---- For the effects (effect/, player/attack.c): all take any effect's or hit's owner ---- */

/* Whether it is a friend, whose effects hurt nothing */
int CoopFriendShots_Owns(const void *owner);
/* Where the friend is and how it looks, as the effect follows its caster; NULL: it is no friend's */
Vector4 *CoopFriendShots_Place(const EffectActor *effect);
Vector4 *CoopFriendShots_Rotation(const EffectActor *effect);
int CoopFriendShots_Weapon(const EffectActor *effect); /* -1: no friend's */
int CoopFriendShots_Strength(const EffectActor *effect);
/* The sounds of its own that a friend's spell or weapon has where the player's own has one (coop_banks.h) */
void CoopFriendShots_PlaySpell(const EffectActor *effect);
void CoopFriendShots_PlayWeapon(const EffectActor *effect); /* as EffectWeaponSound_Start (kind 99) */

#endif
