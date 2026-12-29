/* RetroAchievements (issue 206): the achievements the site has for King's Field IV on the PS2, earned in the port, by
   the site's rules for ports (docs.retroachievements.org/general/recomps-and-decomps): Casual mode only, so no
   leaderboards; the game known by the player's own disc; the site's own client library (third_party/rcheevos)
   decides what is earned.

   Off until the player signs in (the player menu's General tab). The site's token is kept in the data folder's
   retroachievements.json, never the password, and neither is in a problem report. Not there in a headless run or with
   a pad script, except with KF4_RA_HOST (a stand-in server: tests).

   All on the game's thread; the network has a thread of its own ("kf4-cheevos"). */
#ifndef PORT_ACHIEVEMENTS_H
#define PORT_ACHIEVEMENTS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int port_achievements_available(void);

/* Each vblank while the game runs (1), and each picture while the menu holds it still (0) */
void port_achievements_vblank(int game_runs);
/* A save or state was loaded: what an achievement had counted so far is forgotten */
void port_achievements_play_jumped(void);

void port_achievements_sign_in(const char *user, const char *password);
void port_achievements_sign_out(void);
/* The name signed in with, "" when not signed in */
const char *port_achievements_user(void);
/* How it stands, for the menu: "12 of 100 achievements earned", "Signing in...", why it did not work; "" for nothing */
const char *port_achievements_status(void);

/* (game/achievement_memory.c) Copies `bytes` of the PS2 game's memory from the RetroAchievements address `address`
   out of the port's own variables; the bytes copied, 0 when no variable is known there. */
uint32_t port_achievement_memory(uint32_t address, uint8_t *to, uint32_t bytes);

#ifdef __cplusplus
}
#endif

#endif
