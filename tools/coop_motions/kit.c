/* kit.c: the co-op figure's motions for tools/coop_motions/solve.py: the game's own code, asked for a whole motion at once.
   Built by it as a shared library. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_arm.h"
#include "coop_pose.h"

enum { KEYS = 10, SETTLES = 60 };

typedef struct {
    CoopSkeleton skeleton;
    CoopMove standing;
    float stance[COOP_POSE_BONES][16];
    CoopHands hands;
    CoopSwingHit hit;
    CoopWeaponFile file;
    CoopKey keys[COOP_SWING_PARTS][KEYS];
    CoopMotion motions[COOP_SWING_PARTS];
} Kit;

static uint8_t *read_all(const char *name, size_t *size) {
    FILE *file = fopen(name, "rb");
    uint8_t *data = malloc(0x200000);

    *size = file != NULL && data != NULL ? fread(data, 1, 0x200000, file) : 0;
    if (file != NULL) {
        fclose(file);
    }
    return data;
}

/* a figure in a stance with a weapon, going ahead and aside (a second), the sides of its speed it has settled into */
Kit *kit_open(const char *stance, const char *weapon, int number, int hands, float from, float to, float ahead, float aside) {
    const float travel[3] = {aside / 30.0f, 0.0f, -ahead / 30.0f};
    Kit *kit = calloc(1, sizeof(*kit));
    const CoopMove nowhere = {0};
    size_t size;
    uint8_t *data = read_all(stance, &size);
    int i;

    if (!CoopSkeleton_Read(data, size, &kit->skeleton)) {
        return NULL;
    }
    free(data);
    kit->skeleton.armed = number != 1000;
    data = read_all(weapon, &size);
    kit->hit = (CoopSwingHit){from, to};
    if (!CoopSkeleton_Wield(&kit->skeleton, data, size, number, (CoopHands)hands, kit->hit)) {
        return NULL;
    }
    CoopWeaponFile_Read(data, size, hands == COOP_HANDS_BOW ? 2 : 1, &kit->file);
    free(data);
    kit->hands = kit->skeleton.swing.hands;
    for (i = 0; i < SETTLES; i++) {
        CoopMove_Step(&kit->standing, &kit->skeleton, travel, 0.0f, 30.0f);
    }
    kit->standing.busy = 1.0f;
    CoopMove_Matrices(&nowhere, &kit->skeleton, kit->stance); /* (on no ground yet: the stance as the file has it, which the game adds a motion to) */
    return kit;
}

/* keys: when, then the channels, one after another */
void kit_set(Kit *kit, int part, float settles, int count, const float *keys) {
    const CoopMotion *motion = kit->motions;
    CoopMotions motions = {part == COOP_SWING_STRIKE ? &motion[COOP_SWING_STRIKE] : NULL, &motion[COOP_SWING_AIM], &motion[COOP_SWING_LOOSE]};

    memcpy(kit->keys[part], keys, (size_t)count * sizeof(CoopKey));
    kit->motions[part] = (CoopMotion){settles, (uint32_t)count, kit->keys[part]};
    CoopSwing_Make(&kit->skeleton.swing, &motions, kit->hands, kit->hit, &kit->file, kit->stance);
}

float kit_length(Kit *kit, int part) {
    return CoopSwing_Length(&kit->skeleton.swing, (CoopSwingPart)part);
}

float kit_when(Kit *kit, int part, int key) { /* the stance's is 0 in a strike */
    return kit->skeleton.swing.curves[part].when[key];
}

void kit_tip(Kit *kit, float tip[3]) {
    memcpy(tip, kit->file.tip, sizeof(kit->file.tip));
}

/* the middle's x and y, the radius, the edge's angle */
void kit_handle(Kit *kit, float handle[4]) {
    memcpy(handle, kit->skeleton.handle.middle, sizeof(kit->skeleton.handle.middle));
    handle[2] = kit->skeleton.handle.radius;
    handle[3] = kit->skeleton.handle.edge;
}

/* frames `first`, and `step` on from that: the bones, both arms' joints, and the pose */
void kit_play(Kit *kit, int part, float look, float first, float step, int count, float *bones, float *joints, float *poses) {
    int i;

    for (i = 0; i < count; i++) {
        float (*out)[16] = (float (*)[16])(bones + i * COOP_POSE_BONES * 16);
        CoopMove move = kit->standing;

        move.look = look;
        CoopSwing_Pose(&kit->skeleton.swing, (CoopSwingPart)part, first + step * (float)i, &move.swing);
        CoopMove_Matrices(&move, &kit->skeleton, out);
        CoopJoints_Of(COOP_ARM_RIGHT, out, joints + i * 2 * COOP_JOINTS);
        CoopJoints_Of(COOP_ARM_LEFT, out, joints + (i * 2 + 1) * COOP_JOINTS);
        memcpy(poses + i * COOP_CHANNELS, move.swing.at, sizeof(move.swing.at));
    }
}
