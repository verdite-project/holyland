/* coop.h: PC-only. Co-op's side of the game (port/include/port/coop.h has the room). A guest plays in the host's world:
   its own game is quick saved and set aside, its character there is its own and starts new, and leaving puts its game
   back as it was. Everyone shares the world. Each has its own pack and purse, and gets one of whatever
   another finds (coop_pack.h). Who falls sees through a friend's eyes until it can stand
   up beside them (coop_fallen.h). When all are down, the world and everyone's
   character go back to the host's last save.

   Each creature is run by the machine of the player it is nearest to, by the game's own code, and shown on the others
   where that machine says it is; so what a player is hit by is always judged on that player's own machine.

   All on the game's thread. Outside a room every function does nothing and says the game's own way is to be taken. */
#ifndef COOP_H
#define COOP_H

#include "common.h"
#include "entity/entity.h"

/* Quick_PollGame, at the main loop's end: what the menu asked for, guests' arrival, and the way home */
void Coop_PollGame(void);
/* Quick_PollTitle, each frame of the title and game over screens: 1 when the host's world is ready to start from there */
int Coop_PollTitle(void);
/* Each vblank, menus and loads too: keeps the connection alive */
void Coop_Vblank(void);
/* The main loop, after Entity_UpdateAll: what the others did, and telling them what was done here */
void Coop_AfterCreatures(void);
/* From GameLoop_ResetSystems: a session starts; one that co-op did not ask for ends the room */
void Coop_SessionStarts(void);
/* With the HUD: the names over the others' heads */
void Coop_DrawNames(void);

/* Why quick saves (`loading` 0), quick loads and teleports (1) are not for now; NULL: they are */
const char *Coop_WhyNot(int loading);
/* A save point's save: 1 when it is the host's to write, which is then asked to */
int Coop_SaveIsTheHosts(void);
/* This machine's game was saved, at a save point or as a quick save: a host's party goes back to it when all are down */
void Coop_GameSaved(void);

/* Entity_UpdateAll: 1 when a creature that is not in this machine's map now is in another's. Which ones a map starts with,
   and when the dead return, is by chance on each machine. */
int Coop_Appears(Entity *entity);
/* Entity_UpdateAll, before a creature's update: puts it where its own machine has it. 1: it is another's to run, and has
   been animated; the game's update is not for it. */
int Coop_RunsElsewhere(Entity *entity);
/* Attack_HitEntity: 1 when the creature is another machine's, which has been told of the hit */
int Coop_HitCreature(Entity *entity, int damage);
/* Attack_LaunchMagicEffect: a creature this machine runs launches a shot; the others are told. Anyone else's: nothing. */
void Coop_Launched(const Entity *owner, int magic, const f32 place[3], const f32 angles[3]);
/* EntityEvent_OnDeath: 1 when what it drops lies on this machine */
int Coop_LeavesDrops(const Entity *entity);
/* EntityEvent_OnDeath: 1 when this machine starts the script of its death */
int Coop_RunsItsEnd(const Entity *entity);

/* Player_AddItem for a thing taken from the world, and gold picked up: the others each get as much. Not for what was bought. */
void Coop_Found(int item);
void Coop_FoundGold(int amount);
/* Around Trade_Run and Smith_Run: a shop's stock is each player's own */
void Coop_TradeStarts(void);
void Coop_TradeEnds(void);

/* Whether another player stands within `reach` of the point: a door that shuts by itself waits for it */
int Coop_PlayerNear(const f32 point[3], f32 reach);
/* Player_UpdateDying, once the player is down: 1 while co-op keeps the game from ending */
int Coop_StaysDown(void);

#endif
