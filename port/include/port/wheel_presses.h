/* The mouse wheel as two buttons (port/sdk/wheel_presses.c): a wheel has no "held", so each notch bound to an action in
   play becomes a press of its own, held long enough for a frame of the game's to see it and let go before the next.
   Turned fast, the presses shorten to keep up; past WHEEL_WAITING_MOST notches the rest are dropped, so a flick of a
   free wheel does not go on pressing after it. Main thread; port/sdk/controls.c has the only one. */
#ifndef PORT_WHEEL_PRESSES_H
#define PORT_WHEEL_PRESSES_H

typedef enum { WHEEL_UP, WHEEL_DOWN, WHEEL_DIRECTIONS } WheelDirection;

/* In reads of the pad, one a vblank */
#define WHEEL_HOLD_READS 6  /* a notch on its own: 100 ms, as a tap of a key */
#define WHEEL_SHORT_READS 2 /* with another notch waiting: a game frame at 30 a second */
#define WHEEL_REST_READS 2  /* let go between two notches the same way */
#define WHEEL_WAITING_MOST 4

/* All zero: at rest */
typedef struct {
    int waiting;              /* notches not pressed yet, up positive, down negative */
    WheelDirection direction; /* of the press now, or the last one */
    int held_reads;           /* reads the press now has been down; 0 when none is */
    int rest_reads;           /* reads still to pass before the same direction is pressed again */
} WheelPresses;

/* The wheel turned: up positive. Notches the other way that still waited are dropped. */
void wheel_presses_turn(WheelPresses *wheel, int notches);

/* Once a vblank: whether each direction is down now (bit 1 << WheelDirection) */
unsigned int wheel_presses_read(WheelPresses *wheel);

#endif
