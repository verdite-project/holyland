/* coop_turn.c: PC-only. (game/coop_turn.h) */
#include <math.h>

#include "coop_turn.h"

static float dot(CoopTurn a, CoopTurn b) {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

static CoopTurn unit(CoopTurn q) {
    float length = sqrtf(dot(q, q));

    if (!(length > 1.0e-6f)) {
        return CoopTurn_None();
    }
    return (CoopTurn){q.x / length, q.y / length, q.z / length, q.w / length};
}

CoopTurn CoopTurn_None(void) {
    return (CoopTurn){0.0f, 0.0f, 0.0f, 1.0f};
}

CoopTurn CoopTurn_About(const float axis[3], float angle) {
    float s = sinf(angle * 0.5f);

    return unit((CoopTurn){axis[0] * s, axis[1] * s, axis[2] * s, cosf(angle * 0.5f)});
}

CoopTurn CoopTurn_Of(const float bone[16]) {
    float m[3][3], trace;
    int i, j;

    for (i = 0; i < 3; i++) {
        const float *row = bone + i * 4;
        float length = sqrtf(row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
        for (j = 0; j < 3; j++) {
            m[i][j] = length > 1.0e-6f ? row[j] / length : (i == j ? 1.0f : 0.0f);
        }
    }
    trace = m[0][0] + m[1][1] + m[2][2];
    if (trace > 0.0f) {
        return unit((CoopTurn){m[1][2] - m[2][1], m[2][0] - m[0][2], m[0][1] - m[1][0], 1.0f + trace});
    }
    if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        return unit((CoopTurn){1.0f + m[0][0] - m[1][1] - m[2][2], m[0][1] + m[1][0], m[0][2] + m[2][0], m[1][2] - m[2][1]});
    }
    if (m[1][1] > m[2][2]) {
        return unit((CoopTurn){m[0][1] + m[1][0], 1.0f + m[1][1] - m[0][0] - m[2][2], m[1][2] + m[2][1], m[2][0] - m[0][2]});
    }
    return unit((CoopTurn){m[0][2] + m[2][0], m[1][2] + m[2][1], 1.0f + m[2][2] - m[0][0] - m[1][1], m[0][1] - m[1][0]});
}

void CoopTurn_Put(CoopTurn q, float bone[16]) {
    bone[0] = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
    bone[1] = 2.0f * (q.x * q.y + q.z * q.w);
    bone[2] = 2.0f * (q.x * q.z - q.y * q.w);
    bone[4] = 2.0f * (q.x * q.y - q.z * q.w);
    bone[5] = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);
    bone[6] = 2.0f * (q.y * q.z + q.x * q.w);
    bone[8] = 2.0f * (q.x * q.z + q.y * q.w);
    bone[9] = 2.0f * (q.y * q.z - q.x * q.w);
    bone[10] = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
}

CoopTurn CoopTurn_Then(CoopTurn first, CoopTurn b) {
    const CoopTurn a = first;

    return unit((CoopTurn){b.w * a.x + b.x * a.w + b.y * a.z - b.z * a.y, b.w * a.y - b.x * a.z + b.y * a.w + b.z * a.x,
                           b.w * a.z + b.x * a.y - b.y * a.x + b.z * a.w, b.w * a.w - b.x * a.x - b.y * a.y - b.z * a.z});
}

CoopTurn CoopTurn_Back(CoopTurn q) {
    return (CoopTurn){-q.x, -q.y, -q.z, q.w};
}

CoopTurn CoopTurn_Between(CoopTurn a, CoopTurn b, float part) {
    float same = dot(a, b), from = 1.0f - part, to = part;

    if (same < 0.0f) {
        b = (CoopTurn){-b.x, -b.y, -b.z, -b.w};
        same = -same;
    }
    if (same < 0.9995f) {
        float angle = acosf(same), whole = sinf(angle);
        from = sinf(from * angle) / whole;
        to = sinf(to * angle) / whole;
    }
    return unit((CoopTurn){a.x * from + b.x * to, a.y * from + b.y * to, a.z * from + b.z * to, a.w * from + b.w * to});
}

CoopTurn CoopTurn_FromTo(const float a[3], const float b[3]) {
    float w = 1.0f + a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

    if (w < 1.0e-4f) { /* (the other way: about any axis square to it) */
        const float x[3] = {0.0f, -a[2], a[1]}, z[3] = {-a[1], a[0], 0.0f}, *axis = fabsf(a[0]) < 0.7f ? x : z;
        return unit((CoopTurn){axis[0], axis[1], axis[2], 0.0f});
    }
    return unit((CoopTurn){a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0], w});
}

void CoopTurn_Apply(CoopTurn turn, const float v[3], float out[3]) {
    const float in[3] = {v[0], v[1], v[2]};
    float m[16];
    int i;

    CoopTurn_Put(turn, m);
    for (i = 0; i < 3; i++) {
        out[i] = in[0] * m[i] + in[1] * m[4 + i] + in[2] * m[8 + i];
    }
}
