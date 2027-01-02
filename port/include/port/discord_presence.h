/* Discord Rich Presence (issue 345; from Verdite's DiscordPresence): while Discord runs on the same computer, the
   player's profile shows the map, the level and the HP, MP and experience, with the time played this session. Off by
   default. Nothing is sent to the network from here: Discord's own program is told, over its local pipe.

   Shown under a Discord application, whose name is the "Playing ..." and whose picture named "holyland" is the large
   one: PORT_DISCORD_APPLICATION, or KF4_DISCORD_APP for a run. Without one the feature is not there
   (port_discord_available is 0 and the player menu leaves its row out).

   In a co-op room the profile also shows how many are in it (port/include/port/coop.h). From a host's, friends can ask to join:
   the name is told here, and the Co-op menu's Let In has Discord hand them the room's code. Who chooses Join on an invite is
   taken to the room as with a typed code. Discord starts a game that is not running by its link discord-<ID>://, which the
   launcher registers (launcher/platform.h) and passes on as --discord-join.

   The game's thread only hands over what is played (port_discord_vblank); a thread of its own, "kf4-discord", started
   when the setting is first on, does all the talking. */
#ifndef PORT_DISCORD_PRESENCE_H
#define PORT_DISCORD_PRESENCE_H

#include <stddef.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The Discord application's ID (discord.com/developers/applications); "" for none yet */
#define PORT_DISCORD_APPLICATION ""
/* That one, or KF4_DISCORD_APP's (the launcher's too) */
static inline const char *port_discord_application(void) {
    const char *given = getenv("KF4_DISCORD_APP");

    return given != NULL ? given : PORT_DISCORD_APPLICATION;
}

int port_discord_available(void);
int port_discord_on(void);
/* (any thread) the setting; off takes the presence away */
void port_discord_set(int on);
/* --discord-join: Discord started the game for an invite, and is to be heard whatever the setting is. Before the first vblank */
void port_discord_expect_join(void);
/* (any thread) Who asks to join this player's room, the first of them; 0: nobody. let_in answers that one */
int port_discord_asker(char *name, size_t size);
void port_discord_let_in(void);

/* (the game's thread, at each vblank) reads the game about once a second while the setting is on */
void port_discord_vblank(void);

#ifdef __cplusplus
}
#endif

#endif
