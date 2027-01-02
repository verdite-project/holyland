/* frame_interp.h: PC-only. HUD drawing that belongs to a place in the world (a name over a head), in the pictures drawn
   between the game's frames (port/platform/frame_interp.c). Without a pin it stays where the game's frame put it while
   the world under it moves on. Everything runs on the game's thread, inside GameLoop_DrawFrame after the world. */
#ifndef GAME_FRAME_INTERP_H
#define GAME_FRAME_INTERP_H

#include "common.h"

/* What game/hud_packet.h draws from here to FrameInterp_EndPin moves on the screen as a place in the world does: at
   `now` in this frame, at `was` in the frame before (the same as `now` where it was not drawn then). Not between
   HudPacket_Begin and HudPacket_End. Nothing with pictures between off. */
void FrameInterp_BeginPin(const f32 now[3], const f32 was[3]);
void FrameInterp_EndPin(void);

#endif
