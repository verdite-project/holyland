/* The line to a Wii Remote on a USB adapter that shows it as Nintendo's own (a DolphinBar in its mode 4): found, set up
   (its camera, MotionPlus, a Nunchuk), read and made to rumble on a thread of its own, the "Wii Remote reader", as setting
   it up takes a second of waits (port/sdk/wii_link.c). One remote: the first that answers.

   Everything here is the main thread's, but what says any thread. Remotes paired with the computer itself over Bluetooth are
   not looked for: there the system's own driver has them.

   For developers: KF4_WII_RECORD=FILE writes the reports as they come, KF4_WII_REPLAY=FILE plays such a file instead of
   a remote, in its own time; with either, KF4_WII_SPEAKER_DUMP=FILE writes what the speaker is sent, as it would sound, as
   a WAV file in real time. */
#ifndef PORT_WII_LINK_H
#define PORT_WII_LINK_H

#include <stddef.h>

#include "port/wii_pointer.h"
#include "port/wii_swing.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int connected;    /* set up, its reports coming in */
    int nunchuk;      /* with a Nunchuk */
    uint32_t buttons; /* WII_BUTTON_: down now, or pressed since the last look */
    int c, z;         /* likewise */
    int swing, nunchuk_swing;
    float stick_x, stick_y; /* right and up positive */
    WiiPointer pointer;
} WiiState;

typedef struct {
    WiiSwingSensitivity swing;
    int remote_swings; /* a swing of the remote does something: the pointer waits while it is swung */
    WiiBarPlace bar;
} WiiLinkSettings;

/* Starts the reader; once. It stops as the program exits. */
void wii_link_start(void);
/* (each poll) Looks for adapters when the computer's devices have changed */
void wii_link_find(void);
/* What the remote does now */
WiiState wii_link_look(void);
void wii_link_set(WiiLinkSettings settings);
void wii_link_rumble(int on);
/* (any thread) Where it points, by the newest report: 0 nowhere */
int wii_link_pointer(WiiPlace *place);
/* (any thread) Whether its speaker is set up, and samples for it, at WII_SPEAKER_HZ; dropped while it is not */
int wii_link_speaker_on(void);
void wii_link_speak(const int16_t *samples, size_t count);

#ifdef __cplusplus
}
#endif

#endif
