/* PC-only: see coop_attack_sounds.h. */
#include "coop_attack_sounds.h"

#include "coop_pose.h"

/* of a weapon's bank */
#define SOUND_DRAWN 0
#define SOUND_STRUCK 1 /* a bow's string let go; a blade on what it cannot cut */
#define NO_SWING_SOUND 0xFFFF

static int begun(const CoopAttackSounds *sounds, const CoopAttackNow *now) {
    return sounds->known && sounds->act_count != now->act_count;
}

/* By its player's own motion, or, when that is not told, by the time since it began */
static int sound_is_due(const CoopAttackSounds *sounds, const CoopAttackNow *now) {
    const float frame = now->act_frame == COOP_FRAME_NOT_TOLD ? sounds->frames : now->act_frame;

    return frame >= now->swing_frame;
}

int CoopAttackSounds_Next(CoopAttackSounds *sounds, const CoopAttackNow *now) {
    const int new_act = begun(sounds, now);

    sounds->known = 1;
    sounds->act_count = now->act_count;
    sounds->frames += 1.0f;
    if (new_act) {
        sounds->frames = 0.0f;
        sounds->waiting = (now->act == COOP_ACT_ATTACK || now->act == COOP_ACT_AIM) && now->swing_sound != NO_SWING_SOUND;
        if (now->act == COOP_ACT_LOOSE || now->act == COOP_ACT_RECOIL) {
            return SOUND_STRUCK;
        }
    }
    if (!sounds->waiting || !sound_is_due(sounds, now)) {
        return COOP_NO_SOUND;
    }
    sounds->waiting = 0;
    return now->act == COOP_ACT_AIM ? SOUND_DRAWN : now->swing_sound;
}
