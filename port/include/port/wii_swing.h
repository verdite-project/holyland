/* A swing of the Wii Remote as a press of a button (port/sdk/wii_swing.c): one press a swing, however long, and none for
   the way back or for pointing quickly. By the accelerometer, and by MotionPlus where there is one.

   Pure: fed each reading in turn, with the time since the last. */
#ifndef PORT_WII_SWING_H
#define PORT_WII_SWING_H

#include "port/wii_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/* How little a swing may be; settings.json's numbers */
typedef enum {
    WII_SWING_OFF,
    WII_SWING_LOW,
    WII_SWING_NORMAL,
    WII_SWING_HIGH,
    WII_SWING_SENSITIVITY_COUNT
} WiiSwingSensitivity;

typedef struct {
    float press_left_s;   /* the press still held this long */
    float calm_s;         /* how long it has been still since */
    float settle_left_s;  /* the pointer is still left alone this long */
    int swung;            /* a swing is under way, or not yet still after it */
} WiiSwing;

/* `turning_deg_s` NULL without MotionPlus. Whether the swing's button is down. */
int wii_swing_update(WiiSwing *swing, WiiSwingSensitivity sensitivity, WiiVector acceleration_g,
                     const WiiVector *turning_deg_s, float elapsed_s);
/* The remote is being swung: what it points at means nothing */
int wii_swing_moving(const WiiSwing *swing);

#ifdef __cplusplus
}
#endif

#endif
