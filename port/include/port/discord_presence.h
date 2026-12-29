/* Discord Rich Presence (issue 345; from Verdite's DiscordPresence): while Discord runs on the same computer, the
   player's profile shows the map, the level and the HP, MP and experience, with the time played this session. Off by
   default. Nothing is sent to the network from here: Discord's own program is told, over its local pipe.

   Shown under a Discord application, whose name is the "Playing ..." and whose picture named "holyland" is the large
   one: PORT_DISCORD_APPLICATION, or KF4_DISCORD_APP for a run. Without one the feature is not there
   (port_discord_available is 0 and the player menu leaves its row out).

   The game's thread only hands over what is played (port_discord_vblank); a thread of its own, "kf4-discord", started
   when the setting is first on, does all the talking. */
#ifndef PORT_DISCORD_PRESENCE_H
#define PORT_DISCORD_PRESENCE_H

#ifdef __cplusplus
extern "C" {
#endif

/* The Discord application's ID (discord.com/developers/applications); "" for none yet */
#define PORT_DISCORD_APPLICATION ""

int port_discord_available(void);
int port_discord_on(void);
/* (any thread) the setting; off takes the presence away */
void port_discord_set(int on);

/* (the game's thread, at each vblank) reads the game about once a second while the setting is on */
void port_discord_vblank(void);

#ifdef __cplusplus
}
#endif

#endif
