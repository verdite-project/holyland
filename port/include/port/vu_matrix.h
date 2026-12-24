/* A VU matrix applied to vectors (vmulax, vmadday, vmaddaz, vmaddw, all four components), the bulk of the game's
   matrix work: four lanes at once in the host's own floats where they give the VU's bits, port/vu_float.h's
   exact arithmetic where they may not.

   The game's threads round toward zero and flush denormals (port/platform/fiber.c), as the VU does. There an
   ordinary value's sum or product has the VU's bits; only the VU's largest values (no infinities, no NaNs) differ.
   With every operand under 2^62 a product is under 2^124 and the sum of four under 2^126: none is reached. So one
   look at the operands decides for the whole matrix. On a thread in another mode, the exact way. */
#ifndef PORT_VU_MATRIX_H
#define PORT_VU_MATRIX_H

#include <stdint.h>
#include <string.h>

#include "port/vu_float.h"

typedef float VuLanes __attribute__((vector_size(16)));
typedef int32_t VuLaneBits __attribute__((vector_size(16)));

/* This thread's floats round toward zero and flush denormals, read and written */
static inline int vu_host_rounds_as_vu(void) {
#if defined(__aarch64__)
    uint64_t fpcr;

    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    return (fpcr & 0x01C00000u) == 0x01C00000u;
#elif defined(__x86_64__)
    return (__builtin_ia32_stmxcsr() & 0xE040u) == 0xE040u;
#else
    return 0;
#endif
}

/* n rows of four floats, every one under 2^62 in magnitude */
static inline int vu_rows_ordinary(const float (*rows)[4], int n) {
    const VuLaneBits magnitude = {0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF};
    const VuLaneBits limit = {0x5E800000, 0x5E800000, 0x5E800000, 0x5E800000};
    VuLaneBits under = {-1, -1, -1, -1};
    uint64_t halves[2];
    int i;

    for (i = 0; i < n; i++) {
        VuLaneBits row;

        memcpy(&row, rows[i], sizeof(row));
        under &= (row & magnitude) < limit;
    }
    memcpy(halves, &under, sizeof(halves));
    return (halves[0] & halves[1]) == UINT64_MAX;
}

/* out = m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3] * v.w, each product rounded before its sum; acc the sum of the
   first three (what the instructions leave in ACC). out may be v. */
static inline void vu_matrix_apply_exact(float *out, float *acc, const float (*m)[4], const float *v) {
    const float x = v[0], y = v[1], z = v[2], w = v[3];
    int i;

    for (i = 0; i < 4; i++) {
        acc[i] = Vu_FAdd(Vu_FAdd(Vu_FMul(m[0][i], x), Vu_FMul(m[1][i], y)), Vu_FMul(m[2][i], z));
        out[i] = Vu_FAdd(acc[i], Vu_FMul(m[3][i], w));
    }
}

/* The matrix m (four rows) applied to each of n vectors. out may be v, not m; acc is the last vector's. */
static inline void vu_matrix_apply_rows(float (*out)[4], float *acc, const float (*m)[4], const float (*v)[4], int n) {
    VuLanes m0, m1, m2, m3, sum = {0, 0, 0, 0};
    int i;

    if (n <= 0) {
        return;
    }
    if (!vu_host_rounds_as_vu() || !vu_rows_ordinary(m, 4) || !vu_rows_ordinary(v, n)) {
        for (i = 0; i < n; i++) {
            vu_matrix_apply_exact(out[i], acc, m, v[i]);
        }
        return;
    }
    memcpy(&m0, m[0], sizeof(m0));
    memcpy(&m1, m[1], sizeof(m1));
    memcpy(&m2, m[2], sizeof(m2));
    memcpy(&m3, m[3], sizeof(m3));
    for (i = 0; i < n; i++) {
        const float x = v[i][0], y = v[i][1], z = v[i][2], w = v[i][3];
        const VuLanes px = m0 * (VuLanes){x, x, x, x}, py = m1 * (VuLanes){y, y, y, y};
        const VuLanes pz = m2 * (VuLanes){z, z, z, z}, pw = m3 * (VuLanes){w, w, w, w};
        VuLanes r;

        sum = px + py;
        sum = sum + pz;
        r = sum + pw;
        memcpy(out[i], &r, sizeof(r));
    }
    memcpy(acc, &sum, sizeof(sum));
}

#endif
