/* magic_aim.h: PC-only. Magic cast at a reticle that a pointer moves about the picture (port/include/port/pad_aim.h), in
   place of straight ahead. With no such reticle everything is as on the PS2. */
#ifndef GAME_MAGIC_AIM_H
#define GAME_MAGIC_AIM_H

/* (player/magic_ladder.c) The angles the player's magic leaves along: the reticle's, or the player's own. It lasts, and
   follows either as they move, as effects keep a pointer to it. */
Vector4 *MagicAim_CastRotation(void);
/* (the effects that look where the player faces) The same for one of the player's spells; the player's own angles for
   any other effect, such as an arrow */
Vector4 *MagicAim_EffectRotation(const EffectActor *effect);
/* (effect/effect.c, before the effects run each frame) */
void MagicAim_Update(void);

#endif
