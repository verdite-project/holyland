/* HDR (issue #394): the game's own light above white, kept and shown.

   The PS2 works out light brighter than white (a texture lit to twice itself, a glow added to what is behind it) and
   cuts it at 255 at each step. With HDR on, the scene renderer does not cut it: its pictures hold a colour over
   PORT_HDR_RANGE, so that 1.0 is that many times white, and the window is an HDR10 one that shows it. Nothing is made
   brighter than the game's sums made it. Alpha is as it always is.

   Here: what the renderer, its shaders (pcr_common.h's SCN_HDR) and the presenter agree on, and the maths of the
   window's picture, which port/platform/shaders/hdr_encode.frag mirrors. No state.

     hdr_test */
#ifndef PORT_HDR_H
#define PORT_HDR_H

#ifdef __cplusplus
extern "C" {
#endif

/* The most light a picture holds, in times white (pcr_common.h's SCN_HDR_RANGE) */
#define PORT_HDR_RANGE 4

/* Normal white and the screen's most, in nits (the player menu's Picture Brightness and Peak Brightness) */
enum {
    PORT_HDR_WHITE_LEAST = 80,
    PORT_HDR_WHITE_MOST = 400,
    PORT_HDR_WHITE_DEFAULT = 200,
    PORT_HDR_PEAK_LEAST = 400,
    PORT_HDR_PEAK_MOST = 4000,
    PORT_HDR_PEAK_DEFAULT = 800 /* (a screen that does not say) */
};

/* The curve that makes light of the picture's values (the player menu's Gamma), HDR or not. White is the same with each. */
enum {
    PORT_GAMMA_AUTO,    /* a CRT's in an HDR window, a monitor's in an ordinary one */
    PORT_GAMMA_MONITOR, /* 2.2: what a PC monitor does with an ordinary window's values */
    PORT_GAMMA_CRT,     /* 2.4, a CRT's as standardised (ITU-R BT.1886), which the game was made on: darker shadows */
    PORT_GAMMA_COUNT
};
/* The gamma of a choice; PORT_GAMMA_AUTO, or one not known: that of automatic, the window's own */
float port_gamma(int choice, int automatic);

/* A picture's channel (1 is white, up to PORT_HDR_RANGE) as light, in times white's */
float port_hdr_light(float channel, float gamma);

/* Light in nits brought under peak_nits: as it is up to where the roll-off begins, which is never under white_nits
   while the peak is above it, then nearer and nearer the peak. Never decreasing, never over the peak. */
float port_hdr_roll_off(float nits, float white_nits, float peak_nits);

/* Nits as HDR10's signal, 0 to 1 (SMPTE ST 2084, "PQ"), and back */
float port_hdr_pq(float nits);
float port_hdr_from_pq(float signal);

#ifdef __cplusplus
}
#endif

#endif
