/* Where the Wii Remote points (port/sdk/wii_pointer.c): the two lights of a sensor bar its camera sees, as a place on the
   screen. The lights tell the roll of the hand, one of them alone is still followed, and with neither in sight
   MotionPlus carries the pointer on, or without it the pointer stays a moment and is gone.

   Pure: fed each reading in turn, with the time since the last. */
#ifndef PORT_WII_POINTER_H
#define PORT_WII_POINTER_H

#include "port/wii_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { WII_BAR_BELOW, WII_BAR_ABOVE } WiiBarPlace; /* the screen */

/* On the screen: 0, 0 its middle, x -1 its left edge to 1 its right, y -1 its top to 1 its bottom; beyond it too */
typedef struct {
    float x, y;
} WiiPlace;
#define WII_POINTER_BEYOND 1.5f /* no further out than this */

typedef struct {
    int shown;            /* there is a place */
    WiiPlace place;
    /* (the rest is wii_pointer.c's own) */
    WiiPlace speed;       /* of the smoothed place, a second */
    float unseen_s;       /* since a light was seen */
    float half_x, half_y; /* half the way from light to light, in the camera's picture, as last seen whole */
    WiiLight left, right; /* the two as last seen, by which a light alone is known */
    WiiVector turning_zero; /* MotionPlus's reading at rest */
    WiiVector turning_lately; /* and about now: the remote is still while the two readings agree */
    float still_s;
} WiiPointer;

/* `swung`: the remote is being swung (wii_swing.h), and the pointer is left where it was */
void wii_pointer_update(WiiPointer *pointer, const WiiReading *reading, WiiBarPlace bar, int swung, float elapsed_s);

/* The reading's turning about MotionPlus's zero, as the pointer has found it */
WiiVector wii_pointer_turning(const WiiPointer *pointer, const WiiReading *reading);

/* The right stick that turns the view to where the pointer is, each axis -1 to 1 (y down): nothing within the calm zone
   (`calm_percent` of the way to the edges), all the way at the edge */
#define WII_CALM_MIN 5
#define WII_CALM_MAX 60
#define WII_CALM_DEFAULT 25
WiiPlace wii_pointer_stick(const WiiPointer *pointer, int calm_percent);

#ifdef __cplusplus
}
#endif

#endif
