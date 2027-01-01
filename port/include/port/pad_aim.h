/* Where the player aims in the picture with a pointer (a Wii Remote's: port/include/port/wii_remote.h), as the game reads
   it: once a vblank, kept in a recording and played from a pad script (its aim=X,Y: port/sdk/libpad.c). */
#ifndef PORT_PAD_AIM_H
#define PORT_PAD_AIM_H

/* 0 to 1 across and down the picture; 0: nowhere */
int port_pad_aim(float *x, float *y);

#endif
