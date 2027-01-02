/* coop_attack_sounds_test: when a co-op friend's weapon is heard (game/coop_attack_sounds.h). */
#include "coop_attack_sounds.h"

#include <stdio.h>
#include <stdlib.h>

#include "coop_pose.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))

static CoopAttackNow act(int what, int count, float frame) {
    return (CoopAttackNow){.act = what, .act_count = count, .act_frame = frame, .swing_sound = 0, .swing_frame = 8.0f};
}

/* The sound of the next frame of it */
static int next(CoopAttackSounds *sounds, CoopAttackNow now) {
    return CoopAttackSounds_Next(sounds, &now);
}

static void swing(void) {
    CoopAttackSounds sounds = {0};

    CHECK(next(&sounds, act(COOP_ACT_ATTACK, 3, 20.0f)) == COOP_NO_SOUND); /* (it was over before this player came) */
    CHECK(next(&sounds, act(COOP_ACT_ATTACK, 4, 2.0f)) == COOP_NO_SOUND);
    CHECK(next(&sounds, act(COOP_ACT_ATTACK, 4, 7.0f)) == COOP_NO_SOUND);
    CHECK(next(&sounds, act(COOP_ACT_ATTACK, 4, 9.0f)) == 0);
    CHECK(next(&sounds, act(COOP_ACT_ATTACK, 4, 10.0f)) == COOP_NO_SOUND); /* once */
    CHECK(next(&sounds, act(COOP_ACT_RECOIL, 5, COOP_FRAME_NOT_TOLD)) == 1);
    CHECK(next(&sounds, act(COOP_ACT_RECOIL, 5, COOP_FRAME_NOT_TOLD)) == COOP_NO_SOUND);
}

static void swing_not_told(void) {
    CoopAttackSounds sounds = {.known = 1};
    int i;

    for (i = 0; i < 8; i++) {
        CHECK(next(&sounds, act(COOP_ACT_ATTACK, 1, COOP_FRAME_NOT_TOLD)) == COOP_NO_SOUND);
    }
    CHECK(next(&sounds, act(COOP_ACT_ATTACK, 1, COOP_FRAME_NOT_TOLD)) == 0);
}

static void stopped_short(void) {
    CoopAttackSounds sounds = {.known = 1};
    int i;

    CHECK(next(&sounds, act(COOP_ACT_ATTACK, 1, 2.0f)) == COOP_NO_SOUND);
    for (i = 0; i < 30; i++) {
        CHECK(next(&sounds, act(COOP_ACT_DOWN, 2, COOP_FRAME_NOT_TOLD)) == COOP_NO_SOUND);
    }
}

static void silent_weapon(void) {
    CoopAttackSounds sounds = {.known = 1};
    CoopAttackNow now = act(COOP_ACT_ATTACK, 1, 30.0f);

    now.swing_sound = 0xFFFF;
    CHECK(next(&sounds, now) == COOP_NO_SOUND);
}

static void bow(void) {
    CoopAttackSounds sounds = {.known = 1};
    int i, heard = 0;

    for (i = 0; i < 40; i++) {
        heard += next(&sounds, act(COOP_ACT_AIM, 1, COOP_FRAME_NOT_TOLD)) == 0;
    }
    CHECK(heard == 1);
    CHECK(next(&sounds, act(COOP_ACT_LOOSE, 2, COOP_FRAME_NOT_TOLD)) == 1);
    CHECK(next(&sounds, act(COOP_ACT_NONE, 3, COOP_FRAME_NOT_TOLD)) == COOP_NO_SOUND);
}

int main(void) {
    swing();
    swing_not_told();
    stopped_short();
    silent_weapon();
    bow();
    return 0;
}
