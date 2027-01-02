/* coop_attack_sounds.h: PC-only. When a co-op friend's weapon is heard: the swing at the frame of its motion the player's own is
   (Player_SwingWeapon), a bow as it is drawn and as it is let go (Player_DrawBow, Player_PlayEquipSound), and a blow that bounced
   off (Player_BounceWeapon). No game in it: tests/coop_attack_sounds_test.c. */
#ifndef COOP_ATTACK_SOUNDS_H
#define COOP_ATTACK_SOUNDS_H

#define COOP_NO_SOUND (-1)

/* A friend's, kept from frame to frame; zero: nothing heard of it yet */
typedef struct {
    int known;       /* an act of it has been seen, so that the next is a new one */
    int act_count;
    int waiting;     /* this act's sound is still to come */
    float frames;    /* since it began */
} CoopAttackSounds;

typedef struct {
    int act, act_count;  /* CoopAct; the count changes when it is done again */
    float act_frame;     /* of its player's own motion of the weapon; COOP_FRAME_NOT_TOLD */
    int swing_sound;     /* PlayerItemDef.draw_sound_id; 0xFFFF: none */
    float swing_frame;   /* PlayerItemDef.draw_sound_frame */
} CoopAttackNow;

/* Each frame: the sound of its weapon's bank to play now, or COOP_NO_SOUND */
int CoopAttackSounds_Next(CoopAttackSounds *sounds, const CoopAttackNow *now);

#endif
