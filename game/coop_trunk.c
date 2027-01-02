/* coop_trunk.c: PC-only. (game/coop_trunk.h) */
#include <math.h>
#include <string.h>

#include "coop_arm.h"
#include "coop_trunk.h"

#define WALKING_HIPS 0.5f    /* of a motion's turn and shift of the hips, what a walk takes away */
#define NECK_FOLLOWS 0.55f   /* of the chest's turning */
#define HEAD_FOLLOWS 0.18f
#define NECK_LOOKS 0.65f     /* of the look: the head's share is the rest up to all of it */

static const int all[] = {HIPS, WAIST, CHEST, NECK, HEAD, RIGHT_THIGH, LEFT_THIGH, RIGHT_SHIN, LEFT_SHIN, RIGHT_FOOT, LEFT_FOOT,
                          RIGHT_SHOULDER, RIGHT_ARM, RIGHT_FOREARM, RIGHT_HAND, RIGHT_HELD, LEFT_SHOULDER, LEFT_ARM, LEFT_FOREARM, LEFT_HAND, LEFT_HELD};
static const int over_waist[] = {CHEST, NECK, HEAD, RIGHT_SHOULDER, RIGHT_ARM, RIGHT_FOREARM, RIGHT_HAND, RIGHT_HELD,
                                 LEFT_SHOULDER, LEFT_ARM, LEFT_FOREARM, LEFT_HAND, LEFT_HELD};
static const int neck_up[] = {NECK, HEAD}, head[] = {HEAD};

#define TURN_ABOUT(which, about, turn, bones) CoopBones_TurnAbout(which, (int)(sizeof(which) / sizeof(which[0])), about, turn, bones)

static const float x[3] = {1.0f, 0.0f, 0.0f}, y[3] = {0.0f, 1.0f, 0.0f}, z[3] = {0.0f, 0.0f, 1.0f};

/* yaw, then pitch and roll as the figure, and not the turned bone, has them */
static CoopTurn turn_of(const float angles[3]) {
    return CoopTurn_Then(CoopTurn_Then(CoopTurn_About(y, angles[0]), CoopTurn_About(x, angles[1])), CoopTurn_About(z, angles[2]));
}

static void angles_of(const float bone[16], float angles[3]) {
    /* (a column of the bone's matrix is where its axes go along the figure's own axis) */
    angles[1] = asinf(fminf(fmaxf(bone[6], -1.0f), 1.0f));
    angles[0] = atan2f(-bone[2], bone[10]);
    angles[2] = atan2f(-bone[4], bone[5]);
}

void CoopTrunk_Of(float bones[COOP_POSE_BONES][16], float hips[3], float chest[3]) {
    angles_of(bones[HIPS], hips);
    angles_of(bones[CHEST], chest);
}

/* to what turn a bone with these angles goes when so much is added to them */
static CoopTurn from_to(const float was[3], const float more[3]) {
    const float now[3] = {was[0] + more[0], was[1] + more[1], was[2] + more[2]};

    return CoopTurn_Then(CoopTurn_Back(turn_of(was)), turn_of(now));
}

static void place_of(const float bone[16], float place[3]) {
    memcpy(place, bone + 12, 3 * sizeof(float));
}

/* A bone carried along by the chest keeps to where it was turned, but for this part */
static void keep_turn(const int *which, int count, CoopTurn was, CoopTurn look, float follows, float bones[COOP_POSE_BONES][16]) {
    float *bone = bones[which[0]], about[3];
    CoopTurn now = CoopTurn_Of(bone), to = CoopTurn_Then(CoopTurn_Between(was, now, follows), look);

    place_of(bone, about);
    CoopBones_TurnAbout(which, count, about, CoopTurn_Then(CoopTurn_Back(now), to), bones);
}

void CoopTrunk_Turn(const CoopSwingPose *pose, const CoopSwingPose *stance, const CoopTrunkWay *way, float bones[COOP_POSE_BONES][16]) {
    const CoopTurn neck_was = CoopTurn_Of(bones[NECK]), head_was = CoopTurn_Of(bones[HEAD]);
    const float *at = pose->at, part = way->part, walk = 1.0f - WALKING_HIPS * way->walking, look = -way->look * at[COOP_LOOKS] * part;
    float hips[3], chest[3], more_hips[3], more_chest[3], about[3], along[3];
    int i;

    CoopTrunk_Of(bones, hips, chest);
    for (i = 0; i < 3; i++) {
        /* (pitch the walk leaves as the stance has it; of the yaw and roll it has let go, the key is counted from straight) */
        float let_go = i == 1 ? 0.0f : way->upright * at[COOP_WEIGHT];
        more_hips[i] = part * walk * (at[COOP_HIPS_YAW + i] + let_go * stance->at[COOP_HIPS_YAW + i]);
        more_chest[i] = part * (at[COOP_CHEST_YAW + i] + let_go * stance->at[COOP_CHEST_YAW + i]);
    }
    more_chest[1] += COOP_LOOK_CHEST * look;
    along[0] = part * walk * at[COOP_HIPS_LEFT];
    along[1] = part * at[COOP_HIPS_DOWN];
    along[2] = -part * walk * at[COOP_HIPS_AHEAD];

    place_of(bones[HIPS], about);
    TURN_ABOUT(all, about, from_to(hips, more_hips), bones);
    place_of(bones[CHEST], about);
    TURN_ABOUT(over_waist, about, CoopTurn_Then(CoopTurn_Back(from_to(hips, more_hips)), from_to(chest, more_chest)), bones);
    keep_turn(neck_up, 2, neck_was, CoopTurn_About(x, 0.5f * NECK_LOOKS * look), NECK_FOLLOWS, bones);
    keep_turn(head, 1, head_was, CoopTurn_About(x, NECK_LOOKS * look), HEAD_FOLLOWS, bones);
    for (i = 0; i < COOP_POSE_BONES; i++) {
        bones[i][12] += along[0];
        bones[i][13] += along[1];
        bones[i][14] += along[2];
    }
}
