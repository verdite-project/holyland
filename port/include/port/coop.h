/* Co-op (port/coop/coop.cpp): the room this player is in, between the player menu (any thread), the game's side
   (game/coop.c, the game's thread) and the room itself (port/coop/coop_room.hpp). Rooms are private: whoever is given the
   host's code can join, and no one else learns of one. In a build without its submodules co-op is not available and
   everything here does nothing. */
#ifndef PORT_COOP_H
#define PORT_COOP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_COOP_OTHERS 3 /* a room of four, less this player */

/* ---- The player menu ---- */
int port_coop_available(void);
typedef enum { PORT_COOP_OFF, PORT_COOP_STARTING, PORT_COOP_IN_ROOM } PortCoopState;
PortCoopState port_coop_state(void);
int port_coop_hosting(void);
/* Asked for here, done by the game once it is in play */
void port_coop_ask_host(void);
void port_coop_ask_join(const char *code); /* in either case, spaces and dashes left out */
void port_coop_ask_leave(void);
int port_coop_code_valid(const char *code);
const char *port_coop_code(void);   /* this room's, "" outside one; until the next call on the same thread */
const char *port_coop_status(void); /* a line of words for the menu; the same */
/* The n-th other player's name, 0 when there is none; the host can send it away */
int port_coop_player_name(int n, char *name, size_t size);
void port_coop_ask_send_away(int n);

/* ---- The game ---- */
typedef struct {
    uint8_t map; /* MapSlot.tag */
    float place[3]; /* in the map's own coordinates */
    float heading;
} PortCoopPlace;

#define PORT_COOP_NO_FRAME 255
typedef struct {
    PortCoopPlace at;
    uint8_t act, act_count, hurt; /* CoopAct (game/coop_pose.h) */
    uint8_t act_frame;            /* of its weapon's motion; PORT_COOP_NO_FRAME: none to tell */
    float look;                   /* radians up */
    uint8_t health;               /* hundredths */
    uint8_t worn[6];              /* weapon, shield, head, body, arms, legs: PlayerState's numbers */
    uint32_t told_ms; /* by the vblanks, which the game walks by */
} PortCoopPose;

typedef struct {
    uint8_t spawn, type, motion, motion_count;
    uint16_t hit_points, distance;
    float place[3], heading;
} PortCoopCreature;

typedef enum { PORT_COOP_STATE, PORT_COOP_COUNTS, PORT_COOP_PURSE, PORT_COOP_DROPPED_ITEMS, PORT_COOP_TRIGGER_ITEMS } PortCoopRegionKind;
typedef struct {
    void *bytes;
    size_t size;
    PortCoopRegionKind kind;
} PortCoopRegion;

typedef enum {
    PORT_COOP_NO_REQUEST,
    PORT_COOP_OPEN_ROOM, /* to host or to join: port_coop_open(), when the game can */
    PORT_COOP_LEAVE_ROOM
} PortCoopRequest;
PortCoopRequest port_coop_request(void);
void port_coop_open(void);
void port_coop_close(const char *why); /* OWN_WORD, told to the player; NULL: nothing to tell */

typedef enum { PORT_COOP_STAGE_NONE, PORT_COOP_STAGE_WAITING, PORT_COOP_STAGE_ARRIVING, PORT_COOP_STAGE_PLAYING, PORT_COOP_STAGE_OVER } PortCoopStage;
PortCoopStage port_coop_stage(void);

/* What the network brought. The shared world changes only with `may_change_world`; 1 when it did. */
int port_coop_poll(int may_change_world);
void port_coop_share(const PortCoopRegion *regions, int count);
int port_coop_shared(void);
void port_coop_stand(const PortCoopPlace *place); /* the host's, where guests arrive */
uint32_t port_coop_arrival(PortCoopPlace *place);  /* a guest's; the host's world's number */
void port_coop_arrived(void);

void port_coop_tell_pose(const PortCoopPose *pose);
void port_coop_tell_creatures(uint8_t map, const PortCoopCreature *creatures, int count);
void port_coop_tell_hit(uint8_t map, uint8_t spawn, uint8_t type, int damage);
void port_coop_tell_world(void);
void port_coop_ask_save(void); /* a guest at a save point */
void port_coop_wipe(void);     /* the host: everyone was down */
void port_coop_welcome_all(void);
int port_coop_take_save(void);
int port_coop_take_wipe(void);
int port_coop_next_hit(uint8_t *map, uint8_t *spawn, uint8_t *type, int *damage);

/* The n-th other player as it is shown now (0: none, or not seen lately); `peer` tells players apart, never 0 */
int port_coop_player(int n, PortCoopPose *pose, uint64_t *peer);
int port_coop_player_count(void);
/* 1: another player's machine runs this creature; `creature` is what it last said of it */
int port_coop_creature(uint8_t map, uint8_t spawn, uint16_t distance, PortCoopCreature *creature);

/* A guest's character in one host's worlds: <data folder>/coop/character-<world>.bin. Read: 1 when all `size` bytes were. */
int port_coop_character_read(uint32_t world, void *bytes, size_t size);
void port_coop_character_write(uint32_t world, const void *bytes, size_t size);

#ifdef __cplusplus
}
#endif
#endif
