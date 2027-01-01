/* coop_motions.c: PC-only. (game/coop_motions.h) Written by tools/coop_motions/solve.py from its motions.py: change the motion
   there and not the numbers here. */
#include <stddef.h>

#include "coop_motions.h"

/* as CoopChannel has them: turns are yaw, pitch and roll; a foot ahead, to the left, turned, and its heel; an arm as CoopJoint */
#define TRUNK(...) __VA_ARGS__  /* hips, chest */
#define WEIGHT(...) __VA_ARGS__ /* the hips to the left, down, ahead */
#define FEET(...) __VA_ARGS__   /* right, left */
#define ARMS(...) __VA_ARGS__   /* right, left; then tilt, right slide, left slide, looks, draw */

/* One hand, from over the right shoulder down to the left; the right foot passes the left with it */
static const CoopKey cut_keys[] = {
    {0.34f, {TRUNK(16, -1, 0, 26, -3, -2), WEIGHT(-2, 2, -4), FEET(0, 0, 8, 0, 0, 0, 0, 0),
         ARMS(-28, -24, -28, 125, 65, -4, -1.9f, -81, -69, -24, 124, 10, -2, 0.4f), 27, 0, 0, 0, 0}},
    {0.68f, {TRUNK(28, -4, 0, 46, -9, -5), WEIGHT(-3, 4, -8), FEET(0, 0, 14, 0, 0, 0, 0, 0),
         ARMS(10, -16, 7, 119, 81, -1.8f, -1.2f, -59, -65, -16, 123, 10, -3, 0.1f), 16, 0, 0, 0, 0}},
    {0.89f, {TRUNK(2, 2, 0, 18, 1, -4), WEIGHT(0, 5, 6), FEET(20, 0, 6, 0, 0, 0, 0, 0),
         ARMS(11, -32, 14, 117, 88, -8, -8, -66, -42, -21, 115, 10, -3, 0.3f), 42, 0, 0, 0, 0}},
    {1.1f, {TRUNK(-20, 7, 0, -18, 13, 2), WEIGHT(0, 9, 17), FEET(38, 0, 0, 0, 0, 0, 0, 20),
         ARMS(14, -34, -28, 82, 88, -23, -19, -70, -26, -20, 99, 10, -3, 0.1f), 42, 0, 0, 0.7f, 0}},
    {1.9f, {TRUNK(-30, 10, 0, -40, 20, 5), WEIGHT(1, 11, 20), FEET(38, 0, 0, 0, 0, 0, 0, 34),
         ARMS(-12, -28, -46, 95, 88, -29, -22, -82, -29, -6, 91, 10, -3, 0), 42, 0, 0, 0.7f, 0}},
    {2.25f, {TRUNK(-31, 10, 0, -44, 20, 5), WEIGHT(1, 11, 19), FEET(38, 0, 0, 0, 0, 0, 0, 32),
         ARMS(-17, -22, -64, 94, 88, -18, -12, -78, -31, -14, 86, 10, -3, 0.1f), 42, 0, 0, 0.7f, 0}},
};
static const CoopMotion cut = {14, 6, cut_keys};

/* One hand, from over the left shoulder down to the right: the knights' swords */
static const CoopKey cut_back_keys[] = {
    {0.3f, {TRUNK(4, 0, 0, 4, -2, 0), WEIGHT(0, 2, -3), FEET(0, 0, 0, 0, 0, 0, 0, 0),
         ARMS(-17, -23, -20, 119, 56, -6, -3, -82, -50, -24, 112, 11, -3, 0.2f), 41, 0, 0, 0, 0}},
    {0.66f, {TRUNK(-14, -3, 0, -32, -7, 4), WEIGHT(2, 4, -8), FEET(0, 0, 0, 0, 0, 0, -10, 0),
         ARMS(20, -41, -15, 123, 51, -6, -2, -82, -53, -24, 108, 10, -3, 0.2f), 42, 0, 0, 0, 0}},
    {0.88f, {TRUNK(-8, 2, 0, -16, 1, 2), WEIGHT(0, 6, 5), FEET(18, 0, 0, 0, 0, 0, 0, 0),
         ARMS(28, -22, -20, 102, 88, -7, -3, -84, -69, -28, 112, 10, -3, 0.3f), 42, 0, 0, 0, 0}},
    {1.1f, {TRUNK(4, 7, 0, 6, 12, -2), WEIGHT(-1, 9, 15), FEET(34, 0, 4, 0, 0, 0, 0, 16),
         ARMS(28, 13, -50, 50, 88, -22, -18, -95, -95, -33, 121, 10, -3, 1.1f), 42, 0, 0, 0.7f, 0}},
    {1.95f, {TRUNK(16, 9, 0, 30, 17, -5), WEIGHT(-2, 11, 17), FEET(34, 0, 8, 0, 0, 0, 0, 26),
         ARMS(-0.6f, -1.3f, -60, 56, 88, -28, -28, -79, -76, 8, 138, 11, -0.5f, -0.1f), 42, 0, 0, 0.7f, 0}},
    {2.3f, {TRUNK(17, 9, 0, 34, 17, -5), WEIGHT(-2, 11, 16), FEET(34, 0, 8, 0, 0, 0, 0, 24),
         ARMS(-44, -4, -0.7f, 75, 88, -20, -13, -78, -77, 6, 138, 11, -1.4f, -0.2f), 42, 0, 0, 0.7f, 0}},
};
static const CoopMotion cut_back = {13, 6, cut_back_keys};

/* One hand, level, from the left shoulder out to the right */
static const CoopKey backhand_keys[] = {
    {0.3f, {TRUNK(-4, 1, 0, -8, 2, 0), WEIGHT(1, 3, -2), FEET(0, 0, 0, 0, 0, 0, 0, 0),
         ARMS(-33, -32, -35, 111, 36, -8, -0.9f, -64, -22, -31, 108, 9, -2, 0.4f), 42, 0, 0, 0, 0}},
    {0.66f, {TRUNK(-26, 2, 0, -46, 6, 3), WEIGHT(3, 7, -6), FEET(0, 0, 0, 0, 0, 0, -14, 0),
         ARMS(3, -33, -52, 120, 4, -6, 1.3f, -65, -26, -51, 103, 10, -3, 0.7f), 42, 0, 0, 0, 0}},
    {0.88f, {TRUNK(-12, 4, 0, -26, 6, 2), WEIGHT(2, 8, 4), FEET(16, 0, 0, 0, 0, 0, -14, 0),
         ARMS(7, -19, -51, 93, -8, -8, 1.8f, -80, -62, -38, 119, 9, -3, 1.5f), 39, 0, 0, 0, 0}},
    {1.1f, {TRUNK(6, 6, 0, 4, 7, 0), WEIGHT(0, 9, 13), FEET(32, 0, 6, 0, 0, 0, -10, 12),
         ARMS(18, 29, -63, 22, 3, -29, -3, -95, -95, -22, 117, 8, -4, 5), 42, 0, 0, 0.7f, 0}},
    {1.9f, {TRUNK(24, 6, 0, 40, 6, -3), WEIGHT(-2, 9, 13), FEET(32, 0, 12, 0, 0, 0, 0, 20),
         ARMS(24, 20, -87, 8, 59, -32, -13, -89, -94, 13, 133, 10, -3, 0.3f), 42, 0, 0, 0.7f, 0}},
    {2.3f, {TRUNK(27, 5, 0, 48, 4, -4), WEIGHT(-2, 8, 11), FEET(32, 0, 12, 0, 0, 0, 0, 18),
         ARMS(-10, -8, 4, 71, 88, -30, -17, -95, -92, 8, 132, 11, -3, -0.5f), 42, 0, 0, 0.7f, 0}},
};
static const CoopMotion backhand = {15, 6, backhand_keys};

/* One hand, level, from the right to the left, the whole body round with it: the broad swords */
static const CoopKey cut_level_keys[] = {
    {0.32f, {TRUNK(16, 0, 0, 26, 0, 0), WEIGHT(-2, 3, -4), FEET(0, 0, 10, 0, 0, 0, 0, 0),
         ARMS(-46, -32, -13, 111, 52, -6, -2, -71, -56, -15, 126, 10, -3, 0.1f), 42, 0, 0, 0, 0}},
    {0.68f, {TRUNK(34, 1, 0, 56, 2, -2), WEIGHT(-4, 6, -8), FEET(0, 0, 18, 0, 0, 0, 0, 0),
         ARMS(-38, -15, 25, 112, 88, -3, -3, -54, -67, -6, 125, 10, -3, -0.1f), 32, 0, 0, 0, 0}},
    {0.89f, {TRUNK(10, 4, 0, 32, 5, -1), WEIGHT(0, 8, 4), FEET(0, 0, 8, 12, 12, 0, -4, 0),
         ARMS(-38, 12, 47, 112, 88, -4, -5, -60, -54, -15, 124, 10, -3, 0.1f), 38, 0, 0, 0, 0}},
    {1.1f, {TRUNK(-18, 6, 0, -10, 8, 2), WEIGHT(1, 10, 11), FEET(0, 0, -18, 34, 18, 0, -8, 0),
         ARMS(-22, -1.2f, 35, 82, 88, -21, -17, -68, -41, -17, 115, 10, -3, 0.2f), 42, 0, 0, 0.7f, 0}},
    {1.9f, {TRUNK(-40, 7, 0, -50, 9, 4), WEIGHT(2, 10, 13), FEET(0, 0, -34, 48, 18, 0, -10, 0),
         ARMS(-2, -18, -32, 92, 88, -32, -13, -77, -34, -6, 107, 10, -3, 0), 42, 0, 0, 0.7f, 0}},
    {2.3f, {TRUNK(-43, 6, 0, -58, 8, 4), WEIGHT(2, 9, 12), FEET(0, 0, -34, 46, 18, 0, -10, 0),
         ARMS(-27, 19, -9, 102, -80, -23, 21, -81, -29, -3, 100, 10, -3, -0.1f), 42, 0, 0, 0.7f, 0}},
};
static const CoopMotion cut_level = {15, 6, cut_level_keys};

/* One hand, a lunge: the rapiers */
static const CoopKey thrust_keys[] = {
    {0.62f, {TRUNK(24, 1, 0, 40, 0, 0), WEIGHT(-2, 6, -10), FEET(0, 0, 10, 0, 0, 0, 0, 0),
         ARMS(-40, -64, -58, 126, -2, -6, 3, -56, -55, 1.9f, 128, 10, -3, -0.4f), 29, 0, 0, 0, 0}},
    {0.84f, {TRUNK(4, 5, 0, 12, 6, 0), WEIGHT(-1, 9, 8), FEET(26, 0, 4, 0, 0, 0, 0, 0),
         ARMS(-36, -48, -21, 119, 26, -21, -10, -68, -43, -16, 130, 10, -3, 0.2f), 42, 0, 0, 0, 0}},
    {1.05f, {TRUNK(-24, 9, 0, -44, 15, 0), WEIGHT(0, 15, 25), FEET(50, 0, 0, 0, 0, 0, 14, 12),
         ARMS(18, -23, 12, 33, 22, -18, -7, -90, -71, 8, 114, 10, -3, -0.4f), 42, 0, 0, 0.7f, 0}},
    {1.9f, {TRUNK(-26, 10, 0, -48, 16, 0), WEIGHT(0, 16, 27), FEET(50, 0, 0, 0, 0, 0, 14, 16),
         ARMS(31, -20, 1.7f, 8, 15, -10, -3, -80, -85, -8, 112, 10, -3, 0), 42, 0, 0, 0.7f, 0}},
    {2.35f, {TRUNK(-4, 5, 0, -4, 7, 0), WEIGHT(0, 9, 10), FEET(30, 0, 0, 0, 0, 0, 8, 0),
         ARMS(-38, -14, -11, 98, 26, -18, -7, -95, -67, -16, 126, 10, -3, 0.2f), 42, 0, 0, 0.7f, 0}},
};
static const CoopMotion thrust = {10, 5, thrust_keys};

/* Two hands, level, from the right to the left, the hips round before the blade */
static const CoopKey sweep_keys[] = {
    {0.3f, {TRUNK(18, 0, 0, 30, 0, 0), WEIGHT(-2, 4, -4), FEET(0, 0, 12, 0, 0, 0, 0, 0),
         ARMS(-62, -15, -31, 115, 46, 0.4f, 1.4f, -33, -0.9f, -37, 74, 22, -4, 1.8f), 2, 0, 0, 0, 0}},
    {0.66f, {TRUNK(36, 1, 0, 58, 2, -2), WEIGHT(-4, 7, -9), FEET(0, 0, 20, 0, 0, 0, 0, 0),
         ARMS(-53, -5, -15, 125, 57, -0.1f, -0.9f, 10, 12, -43, 138, 16, -2, -0.1f), -6, 0, 0, 0, 0}},
    {0.89f, {TRUNK(10, 4, 0, 34, 5, -1), WEIGHT(0, 9, 4), FEET(0, 0, 8, 12, 14, 0, -4, 0),
         ARMS(-55, -2, -4, 112, 88, 0.9f, -10, 25, 25, -62, 138, 18, -2, -0.2f), 16, 0, 0, 0, 0}},
    {1.1f, {TRUNK(-22, 6, 0, -8, 9, 2), WEIGHT(1, 11, 11), FEET(0, 0, -20, 36, 20, 0, -8, 0),
         ARMS(-39, 6, 15, 90, 88, -10, -13, 11, 20, -58, 132, 11, -1.9f, -1.2f), 42, 0, 0, 0.7f, 0}},
    {1.9f, {TRUNK(-44, 7, 0, -54, 10, 4), WEIGHT(2, 11, 13), FEET(0, 0, -36, 50, 20, 0, -10, 0),
         ARMS(-20, -26, -23, 96, 88, -27, -11, -34, -1.5f, -64, 129, 24, -5, 3), 42, 0, 0, 0.7f, 0}},
    {2.3f, {TRUNK(-47, 6, 0, -62, 9, 4), WEIGHT(2, 10, 12), FEET(0, 0, -36, 48, 20, 0, -10, 0),
         ARMS(-20, -16, -23, 102, -11, -21, 4, -39, 18, -70, 94, 58, -8, 3), 42, 0, 0, 0.7f, 0}},
};
static const CoopMotion sweep = {14, 6, sweep_keys};

/* Two hands, from high over the right shoulder down to the left, with a step: the great swords */
static const CoopKey great_keys[] = {
    {0.3f, {TRUNK(12, -1, 0, 18, -3, 0), WEIGHT(-1, 3, -4), FEET(0, 0, 8, 0, 0, 0, 0, 0),
         ARMS(-38, 8, -16, 107, 33, -5, -1, -9, -3, -21, 69, 11, -3, 0.2f), 33, 0, 0, 0, 0}},
    {0.58f, {TRUNK(24, -5, 0, 34, -11, -4), WEIGHT(-2, 3, -9), FEET(0, 0, 14, 0, 0, 0, 0, 0),
         ARMS(-3, 35, 0.2f, 110, 39, -5, -1.7f, 1.9f, -15, -28, 104, 14, -3, 0.1f), 32, 0, 0, 0, 0}},
    {0.8f, {TRUNK(26, -6, 0, 36, -12, -4), WEIGHT(-2, 6, -9), FEET(0, 0, 14, 0, 0, 0, 0, 0),
         ARMS(6, 32, 5, 111, 45, -5, -1.7f, 9, -16, -30, 138, 13, -3, 0.5f), 32, 0, 0, 0, 0}},
    {0.92f, {TRUNK(2, 3, 0, 14, 2, -2), WEIGHT(0, 8, 6), FEET(20, 0, 4, 0, 0, 0, 0, 0),
         ARMS(20, 2, -1.9f, 95, 63, -7, -4, 25, 9, -32, 138, 16, -2, 0.9f), 42, 0, 0, 0, 0}},
    {1.15f, {TRUNK(-18, 10, 0, -16, 19, 3), WEIGHT(0, 13, 18), FEET(40, 0, 0, 0, 0, 0, 0, 24),
         ARMS(16, -26, -27, 70, 81, -16, -12, -13, 14, -29, 138, 24, -3, 0.7f), 42, 0, 0, 0.7f, 0}},
    {2.0f, {TRUNK(-28, 13, 0, -36, 28, 5), WEIGHT(0, 16, 20), FEET(40, 0, 0, 0, 0, 0, 0, 36),
         ARMS(-10, -19, -46, 78, 88, -18, -12, -5, 7, -23, 128, 8, -2, -0.2f), 42, 0, 0, 0.7f, 0}},
    {2.3f, {TRUNK(-28, 13, 0, -38, 27, 5), WEIGHT(0, 15, 19), FEET(40, 0, 0, 0, 0, 0, 0, 34),
         ARMS(-14, -11, -53, 65, 53, -15, -9, -8, -26, -53, 128, 23, -4, 0.8f), 42, 0, 0, 0.7f, 0}},
};
static const CoopMotion great = {15, 7, great_keys};

/* Two hands, straight down from over the head, the right foot stamping ahead: the katanas */
static const CoopKey straight_keys[] = {
    {0.3f, {TRUNK(8, 0, 0, 8, -2, 0), WEIGHT(0, 2, -3), FEET(0, 0, 0, 0, 0, 0, 0, 0),
         ARMS(-34, 12, -22, 89, 39, -6, -1.3f, -2, 1.8f, -19, 97, 15, -3, -0.2f), 31, 0, 0, 0, 0}},
    {0.62f, {TRUNK(8, -4, 0, 8, -10, 0), WEIGHT(0, 2, -7), FEET(0, 0, 0, 0, 0, 0, 0, 0),
         ARMS(8, 19, -5, 107, 25, -4, -0.3f, 3, -9, -16, 105, 12, -3, 0.2f), 20, 0, 0, 0, 0}},
    {0.86f, {TRUNK(2, 0, 0, 4, -4, 0), WEIGHT(0, 5, 6), FEET(22, 0, 0, 0, 0, 0, 0, 0),
         ARMS(18, 13, -5, 94, 42, -7, -2, 9, -0.4f, -22, 124, 12, -3, 0.6f), 30, 0, 0, 0, 0}},
    {1.1f, {TRUNK(-8, 7, 0, -6, 13, 0), WEIGHT(0, 9, 19), FEET(38, 0, 0, 0, 0, 0, 0, 26),
         ARMS(10, 8, -17, 61, 52, -18, -13, 8, 10, -25, 116, 12, -3, -0.9f), 43, 0, 0, 0.7f, 0}},
    {1.9f, {TRUNK(-8, 9, 0, -8, 18, 0), WEIGHT(0, 12, 20), FEET(38, 0, 0, 0, 0, 0, 0, 30),
         ARMS(-23, 4, -23, 72, 50, -17, -16, -10, 14, -24, 117, 12, -3, 0.2f), 41, 0, 0, 0.7f, 0}},
    {2.3f, {TRUNK(-6, 7, 0, -6, 14, 0), WEIGHT(0, 10, 16), FEET(38, 0, 0, 0, 0, 0, 0, 24),
         ARMS(-38, 5, -21, 78, 71, -10, -4, -10, 12, -30, 117, 14, -3, 0.1f), 34, 0, 0, 0.7f, 0}},
};
static const CoopMotion straight = {14, 6, straight_keys};

/* Two hands on a long haft, from high on the right down across to the left; the right hand slides down it into the blow */
static const CoopKey axe_keys[] = {
    {0.32f, {TRUNK(16, 0, 0, 28, 0, 0), WEIGHT(-2, 3, -4), FEET(0, 0, 10, 0, 0, 0, 0, 0),
         ARMS(-50, 2, 10, 106, 23, -0.3f, -4, -30, 1.7f, -50, 29, 3, -4, 2), 42, 0, 0, 0, 0}},
    {0.64f, {TRUNK(34, -3, 0, 54, -6, -4), WEIGHT(-4, 5, -10), FEET(0, 0, 18, 0, 0, 0, 0, 0),
         ARMS(-11, 3, 7, 109, 52, -7, -3, -21, -27, -17, 63, 11, -3, 0.2f), 41, 0, 0, 0, 0}},
    {0.87f, {TRUNK(12, 3, 0, 30, 2, -2), WEIGHT(0, 8, 4), FEET(0, 0, 8, 12, 14, 0, -4, 0),
         ARMS(-4, -9, -5, 106, 74, -6, -4, 0, -4, -42, 84, 15, -3, 0.7f), 42, 16, 0, 0, 0}},
    {1.1f, {TRUNK(-20, 9, 0, -10, 16, 2), WEIGHT(1, 12, 12), FEET(0, 0, -18, 36, 20, 0, -8, 0),
         ARMS(9, -21, -24, 78, 88, -19, -15, -1.1f, 24, -27, 103, 18, -2, -0.6f), 42, 34, 0, 0.7f, 0}},
    {1.9f, {TRUNK(-34, 15, 0, -36, 32, 4), WEIGHT(2, 19, 14), FEET(0, 0, -28, 50, 22, 0, -8, 0),
         ARMS(-5, -17, -43, 62, 88, -29, -12, -13, 21, -21, 104, 15, -3, 0.5f), 42, 38, 0, 0.7f, 0}},
    {2.25f, {TRUNK(-35, 14, 0, -38, 31, 4), WEIGHT(2, 18, 13), FEET(0, 0, -28, 48, 22, 0, -8, 0),
         ARMS(-16, -8, -22, 58, 18, -32, -1.6f, -2, 22, -28, 60, 23, -3, -0.4f), 42, 36, 0, 0.7f, 0}},
    {2.62f, {TRUNK(-14, 5, 0, -10, 12, 2), WEIGHT(0, 9, 6), FEET(0, 0, -6, 16, 20, 0, -6, 0),
         ARMS(-21, 6, -4, 83, 31, -4, 2, -16, 10, -46, 12, 9, -4, 0.6f), 12, 14, 0, 0, 0}},
};
static const CoopMotion axe = {15, 7, axe_keys};

/* Two hands, straight down onto the ground with all the weight: the pickaxes and Earthquake */
static const CoopKey slam_keys[] = {
    {0.28f, {TRUNK(10, 0, 0, 16, -2, 0), WEIGHT(0, 4, -3), FEET(0, 0, 6, 0, 0, 0, 0, 0),
         ARMS(-35, 15, -6, 78, 25, -2, 2, -42, -14, -52, 57, 4, -3, 2), 11, 8, 0, 0, 0}},
    {0.56f, {TRUNK(10, -6, 0, 14, -12, -2), WEIGHT(0, 2, -8), FEET(0, 0, 6, 0, 0, 0, 0, 0),
         ARMS(10, 13, -11, 107, 47, -5, -3, -10, 11, -30, 99, 18, -3, 0.7f), 40, 20, 0, 0, 0}},
    {0.78f, {TRUNK(8, -8, 0, 12, -15, -2), WEIGHT(0, 3, -9), FEET(0, 0, 6, 0, 8, 0, 0, 0),
         ARMS(22, 11, -8, 108, 54, -6, -1.3f, 2, -5, -20, 98, 11, -3, 0.2f), 38, 24, 0, 0, 0}},
    {0.91f, {TRUNK(2, 4, 0, 4, 4, 0), WEIGHT(0, 9, 4), FEET(0, 0, 4, 14, 22, 0, 0, 0),
         ARMS(35, 4, -11, 88, 73, -8, -4, 11, 7, -23, 127, 12, -3, 0.5f), 42, 34, 0, 0, 0}},
    {1.1f, {TRUNK(-8, 15, 0, -6, 30, 0), WEIGHT(0, 20, 13), FEET(0, 0, 2, 40, 26, 0, 0, 0),
         ARMS(31, 4, -34, 57, 88, -24, -19, 16, 21, -28, 106, 16, -2, -0.3f), 42, 38, 0, 0.7f, 0}},
    {1.8f, {TRUNK(-10, 20, 0, -8, 42, 0), WEIGHT(0, 26, 15), FEET(0, 0, 0, 48, 26, 0, 0, 0),
         ARMS(6, 16, -49, 30, 78, -27, -16, 6, 19, -32, 103, 10, -3, -2), 42, 38, 0, 0.7f, 0}},
    {2.25f, {TRUNK(-8, 20, 0, -6, 43, 0), WEIGHT(0, 25, 14), FEET(0, 0, 0, 46, 26, 0, 0, 0),
         ARMS(-4, 16, -34, 35, 83, -19, -4, -19, 15, -46, 102, 22, -2, -1.2f), 42, 37, 0, 0.7f, 0}},
    {2.6f, {TRUNK(2, 8, 0, 6, 16, 0), WEIGHT(0, 11, 5), FEET(0, 0, 2, 12, 16, 0, 0, 0),
         ARMS(-18, 28, 13, 71, 17, -5, 3, -1.3f, 9, -59, 27, 18, -2, 1.2f), 10, 12, 0, 0, 0}},
};
static const CoopMotion slam = {16, 8, slam_keys};

/* The right fist straight out, off the back foot; the left one guards */
static const CoopKey punch_keys[] = {
    {0.38f, {TRUNK(16, 3, 0, 24, 6, 0), WEIGHT(-1, 6, -3), FEET(0, 0, 10, 0, 0, 0, 0, 0),
         ARMS(-46, 5, -25, 122, -11, -10, 0.3f, -45, -8, 19, 127, -25, -12, 0), 8, 0, 0, 0, 0}},
    {0.7f, {TRUNK(32, 3, 0, 48, 5, 0), WEIGHT(-3, 9, -8), FEET(0, 0, 16, 0, 0, 0, 0, 0),
         ARMS(-42, -26, -49, 138, 6, -9, 0.7f, -34, -5, 28, 119, -34, -12, 0.2f), 8, 0, 0, 0, 0}},
    {1.0f, {TRUNK(-30, 9, 0, -48, 15, 3), WEIGHT(1, 12, 13), FEET(0, 0, -30, 46, 18, 0, -4, 0),
         ARMS(21, -43, -23, 46, -9, -11, 0, -21, 18, -36, 114, 13, -9, 0.1f), 8, 0, 0, 0.7f, 0}},
    {1.5f, {TRUNK(-33, 9, 0, -54, 16, 3), WEIGHT(1, 12, 14), FEET(0, 0, -32, 48, 18, 0, -4, 0),
         ARMS(28, -36, -34, 32, -8, -9, 0.2f, -19, 17, -37, 113, 16, -8, 0.1f), 8, 0, 0, 0.7f, 0}},
    {2.2f, {TRUNK(-2, 5, 0, 0, 8, 0), WEIGHT(0, 8, 3), FEET(0, 0, 0, 8, 18, 0, -4, 0),
         ARMS(-44, -1.6f, -8, 126, -16, -12, 0.2f, -38, -6, -8, 120, -11, -12, 0.2f), 8, 0, 0, 0.7f, 0}},
};
static const CoopMotion punch = {4, 5, punch_keys};

/* A bow: side on, the arrow laid on, then the bow pushed out as the string comes back to the cheek */
static const CoopKey bow_aim_keys[] = {
    {0.34f, {TRUNK(24, 0, 0, 34, 2, 0), WEIGHT(-1, 3, -2), FEET(0, 0, 0, 0, 12, 0, 6, 0),
         ARMS(-27, 29, -57, 81, 32, -8, 0.7f, -32, -40, -28, 91, 36, -7, 0.2f), 0, 0, 0, 1, 0.8f}},
    {0.55f, {TRUNK(36, -1, 0, 52, 0, 0), WEIGHT(-1, 4, -2), FEET(0, 0, 20, 0, 12, 0, 6, 0),
         ARMS(-18, 56, -45, 61, 35, -10, 0.8f, -18, -58, -22, 80, 52, -8, 0.2f), 0, 0, 0, 1, 1}},
    {1.0f, {TRUNK(44, -2, 0, 72, -3, 0), WEIGHT(-2, 5, -1), FEET(0, 0, 34, 0, 12, 0, 6, 0),
         ARMS(24, 9, -57, 130, 88, -1.8f, -1.4f, -1, -50, 7, 20, 22, -5, 0.1f), 0, 0, 0, 1, 1}},
};
static const CoopMotion bow_aim = {12, 3, bow_aim_keys};

/* and let go: the string hand flies back past the ear */
static const CoopKey bow_loose_keys[] = {
    {0.0f, {TRUNK(44, -2, 0, 72, -3, 0), WEIGHT(-2, 5, -1), FEET(0, 0, 34, 0, 12, 0, 6, 0),
         ARMS(24, 9, -57, 130, 88, -1.8f, -1.4f, -1, -50, 7, 20, 22, -5, 0.1f), 0, 0, 0, 1, 1}},
    {1.1f, {TRUNK(44, -2, 0, 76, -3, 0), WEIGHT(-2, 5, -1), FEET(0, 0, 34, 0, 12, 0, 6, 0),
         ARMS(23, -31, -49, 138, 88, -0.1f, 8, -7, -56, 10, 23, 22, -5, 0), 0, 0, 0, 1, 1}},
    {2.1f, {TRUNK(44, -2, 0, 74, -3, 0), WEIGHT(-2, 5, -1), FEET(0, 0, 34, 0, 12, 0, 6, 0),
         ARMS(17, -38, -55, 138, 86, -1.3f, 10, -11, -55, 10, 30, 23, -5, 0), 0, 0, 0, 1, 1}},
};
static const CoopMotion bow_loose = {18, 3, bow_loose_keys};

/* A crossbow: up to the shoulder, and along it */
static const CoopKey crossbow_aim_keys[] = {
    {0.45f, {TRUNK(14, 1, 0, 22, 2, 0), WEIGHT(0, 3, 0), FEET(0, 0, 8, 0, 12, 0, 4, 0),
         ARMS(-57, 18, -42, 74, 14, -9, -9, -4, -95, 75, 8, 27, -3, 0), 0, 0, 0, 1, 0}},
    {1.0f, {TRUNK(22, 1, 0, 34, 3, 0), WEIGHT(-1, 5, 2), FEET(0, 0, 16, 0, 12, 0, 4, 0),
         ARMS(-43, 22, -34, 85, 8, -18, -21, -10, -11, 40, 8, 8, -3, 0), 0, 0, 0, 1, 0}},
};
static const CoopMotion crossbow_aim = {12, 2, crossbow_aim_keys};

/* and its kick */
static const CoopKey crossbow_loose_keys[] = {
    {0.0f, {TRUNK(22, 1, 0, 34, 3, 0), WEIGHT(-1, 5, 2), FEET(0, 0, 16, 0, 12, 0, 4, 0),
         ARMS(-43, 22, -34, 85, 8, -18, -21, -10, -11, 40, 8, 8, -3, 0), 0, 0, 0, 1, 0}},
    {1.0f, {TRUNK(22, 1, 0, 37, -1, 0), WEIGHT(-1, 5, 0), FEET(0, 0, 16, 0, 12, 0, 4, 0),
         ARMS(-47, 15, -31, 94, -2, -22, -16, -6, 62, 32, 8, 3, -3, 0), 0, 0, 0, 1, 0}},
    {2.0f, {TRUNK(22, 1, 0, 34, 3, 0), WEIGHT(-1, 5, 2), FEET(0, 0, 16, 0, 12, 0, 4, 0),
         ARMS(-46, 15, -34, 91, 8, -17, -15, -23, -95, 75, 8, 33, -3, 0), 0, 0, 0, 1, 0}},
};
static const CoopMotion crossbow_loose = {16, 3, crossbow_loose_keys};

/* ---- Whose they are -------------------------------------------------------------------------------------- */

static const struct { int from, to; const CoopMotion *strike; } swords[] = {
    {1000, 1000, &punch},
    {1002, 1002, &thrust}, /* rapiers */
    {1004, 1004, &cut_back}, /* the Knight Sword */
    {1008, 1008, &thrust}, /* Tsunami */
    {1010, 1010, &backhand}, /* Triple Fang */
    {1013, 1013, &sweep}, /* the Bastard Sword */
    {1014, 1014, &straight}, /* Wavecrasher */
    {1015, 1015, &great}, /* the Great Sword */
    {1018, 1018, &slam}, /* the pickaxes */
    {1020, 1020, &cut_back}, /* Frostbite */
    {1024, 1026, &axe}, /* the two-handed axes and hammers */
    {1027, 1027, &backhand}, /* the Queen's Sword */
    {1032, 1036, &backhand}, /* daggers */
    {1037, 1038, &cut_level}, /* the Broad Sword, Venomblade */
    {1039, 1039, &sweep}, /* the Darkwarven sword */
    {1040, 1041, &straight}, /* Windslayer, whole and broken */
    {1042, 1042, &slam}, /* Earthquake */
};

CoopMotions CoopMotions_Of(int number, CoopHands hands) {
    size_t i;

    if (hands == COOP_HANDS_BOW) {
        return (CoopMotions){NULL, &bow_aim, &bow_loose};
    }
    if (hands == COOP_HANDS_CROSSBOW) {
        return (CoopMotions){NULL, &crossbow_aim, &crossbow_loose};
    }
    for (i = 0; i < sizeof(swords) / sizeof(swords[0]); i++) {
        if (number >= swords[i].from && number <= swords[i].to) {
            return (CoopMotions){swords[i].strike, NULL, NULL};
        }
    }
    return (CoopMotions){hands == COOP_HANDS_TWO ? &sweep : &cut, NULL, NULL};
}
