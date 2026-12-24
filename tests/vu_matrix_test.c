/* The VU's matrix arithmetic in the host's floats (port/include/port/vu_matrix.h) and the rotations' cosine and sine
   (port/math/libvu0.c) against the exact arithmetic, bit for bit: ordinary values, zeros of both signs, denormals,
   sums that cancel, and the VU's largest values, in the game threads' float mode and in the host's. */
#include <stdio.h>
#include <string.h>

#include "libvu0.h"
#include "port/platform.h"
#include "port/vu_matrix.h"

static uint32_t seed = 1;
static int failures;

static uint32_t next_random(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static void set_mode(uint32_t mode) {
#if defined(__aarch64__)
    __asm__ volatile("msr fpcr, %0" : : "r"((uint64_t)mode));
#else
    __builtin_ia32_ldmxcsr(mode);
#endif
}

/* kind 0: near 1, as the game's; 1: any ordinary exponent; 2: any bits at all; 3: near the least */
static float value(int kind) {
    uint32_t r = next_random(), sign_and_fraction = next_random() & 0x807FFFFFu;

    switch (r % 16) {
    case 0:
        return vu_float_from_bits(r & 0x80000000u);
    case 1:
        return r & 0x100 ? 1.0f : -1.0f;
    }
    r >>= 8;
    switch (kind) {
    case 0:
        return vu_float_from_bits(sign_and_fraction | (117 + r % 20) << 23);
    case 1:
        return vu_float_from_bits(sign_and_fraction | (r % 189) << 23);
    case 2:
        return vu_float_from_bits(next_random());
    }
    return vu_float_from_bits(sign_and_fraction | (r % 66) << 23);
}

static void compare(const char *what, int kind, const void *got, const void *wanted, size_t size) {
    if (memcmp(got, wanted, size) != 0 && failures++ < 10) {
        printf("%s, values of kind %d: differs from the exact arithmetic\n", what, kind);
    }
}

static void test_matrix(int kind) {
    float m[4][4], v[4][4], got[4][4], wanted[4][4], acc[4], exact_acc[4];
    int i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            m[i][j] = value(kind);
            v[i][j] = value(kind);
        }
    }
    if (next_random() % 4 == 0) { /* (two products that cancel, or nearly) */
        for (j = 0; j < 4; j++) {
            m[1][j] = vu_float_from_bits(vu_float_bits(m[0][j]) ^ 0x80000000u ^ (next_random() & 1));
            v[j][1] = v[j][0];
        }
    }
    for (i = 0; i < 4; i++) {
        vu_matrix_apply_exact(wanted[i], exact_acc, (const float (*)[4])m, v[i]);
    }
    vu_matrix_apply_rows(got, acc, (const float (*)[4])m, (const float (*)[4])v, 4);
    compare("a matrix's rows", kind, got, wanted, sizeof(got));
    compare("the sum left in ACC", kind, acc, exact_acc, sizeof(acc));
    sceVu0MulMatrix(got, m, v);
    compare("sceVu0MulMatrix", kind, got, wanted, sizeof(got));
    vu_matrix_apply_rows(v, acc, (const float (*)[4])m, (const float (*)[4])v, 4);
    compare("a matrix's rows in place", kind, v, wanted, sizeof(got));
}

/* The rotation of an angle in the game's mode (the host's floats) and in the host's (the exact arithmetic). The angle
   is taken from pi/2 in host floats, which round by the mode: the angles are those pi/2 less a float gives exactly. */
static void test_rotation(void) {
    float t = vu_float_from_bits((next_random() & 0x007FF000u) | (110 + next_random() % 20) << 23);
    float angle = 1.57079637f - t, unit[4][4], got[4][4], wanted[4][4];

    set_mode(PORT_MXCSR_HOST);
    angle = 1.57079637f - t;
    if (1.57079637f - angle != t) {
        return;
    }
    sceVu0UnitMatrix(unit);
    sceVu0RotMatrixX(wanted, unit, angle);
    set_mode(PORT_MXCSR_EE);
    sceVu0RotMatrixX(got, unit, angle);
    compare("sceVu0RotMatrixX", 0, got, wanted, sizeof(got));
}

/* One operation in the host's floats (the game's mode) against the exact arithmetic */
static void test_operations(int kind) {
    const float a = value(kind), b = next_random() % 8 == 0 ? vu_float_from_bits(vu_float_bits(a) ^ (next_random() & 0x80000001u)) : value(kind);
    const float got[5] = {vu_host_add(a, b), vu_host_sub(a, b), vu_host_mul(a, b), vu_host_div(a, b), vu_host_sqrt(a)};
    const float wanted[5] = {Vu_FAdd(a, b), Vu_FSub(a, b), Vu_FMul(a, b), Vu_FDiv(a, b), Vu_FSqrt(a)};
    const float root = vu_host_div(a, vu_host_sqrt(b)), exact_root = Vu_FRsqrt(a, b);

    compare("an operation", kind, got, wanted, sizeof(got));
    compare("the reciprocal root", kind, &root, &exact_root, sizeof(root));
}

/* libvu0's vector calls in the game's mode and in the host's (the exact arithmetic) */
static void test_vectors(int kind) {
    float a[4], b[4], result[2][8][4];
    const uint32_t modes[2] = {PORT_MXCSR_HOST, PORT_MXCSR_EE};
    int i;

    for (i = 0; i < 4; i++) {
        a[i] = value(kind);
        b[i] = value(kind);
    }
    memset(result, 0, sizeof(result));
    for (i = 0; i < 2; i++) {
        set_mode(modes[i]);
        sceVu0AddVector(result[i][0], a, b);
        sceVu0SubVector(result[i][1], a, b);
        sceVu0MulVector(result[i][2], a, b);
        sceVu0ScaleVector(result[i][3], a, b[0]);
        sceVu0DivVector(result[i][4], a, b[0]);
        sceVu0OuterProduct(result[i][5], a, b);
        sceVu0Normalize(result[i][6], a);
        result[i][7][0] = sceVu0InnerProduct(a, b);
    }
    compare("a vector call", kind, result[1], result[0], sizeof(result[0]));
}

int main(void) {
    const uint32_t modes[2] = {PORT_MXCSR_EE, PORT_MXCSR_HOST};
    int mode, kind, i;

    for (mode = 0; mode < 2; mode++) {
        set_mode(modes[mode]);
        if (vu_host_rounds_as_vu() != (mode == 0)) {
            printf("mode %d not told\n", mode);
            failures++;
        }
        for (kind = 0; kind < 4; kind++) {
            for (i = 0; i < 300000; i++) {
                test_matrix(kind);
            }
        }
    }
    set_mode(PORT_MXCSR_EE);
    for (kind = 0; kind < 4; kind++) {
        for (i = 0; i < 3000000; i++) {
            test_operations(kind);
        }
        for (i = 0; i < 300000; i++) {
            test_vectors(kind);
        }
    }
    for (i = 0; i < 1000000; i++) {
        test_rotation();
    }
    set_mode(PORT_MXCSR_HOST);
    printf("%s\n", failures ? "FAILED" : "all the same");
    return failures != 0;
}
