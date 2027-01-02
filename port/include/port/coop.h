/* Co-op (port/coop/coop.cpp): the room this player is in, between the player menu (any thread), the game's side
   (game/coop.c, the game's thread) and the room itself (port/coop/coop_room.hpp). A private room is found only by
   whoever is given the host's code; a public one is in the service's list, for everyone. In a build without its submodules co-op is not available and
   everything here does nothing. */
#ifndef PORT_COOP_H
#define PORT_COOP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_COOP_OTHERS 3 /* a room of four, less this player */

/* ---- The rules: the host's choice, everyone's while the room lasts (game/coop_rules.h has what they come to) ---- */
typedef enum { PORT_COOP_HEALTH_NORMAL, PORT_COOP_HEALTH_25, PORT_COOP_HEALTH_50, PORT_COOP_HEALTH_100, PORT_COOP_ENEMY_HEALTH_COUNT } PortCoopEnemyHealth;
typedef enum { PORT_COOP_WAIT_10, PORT_COOP_WAIT_30, PORT_COOP_WAIT_60, PORT_COOP_LONGEST_WAIT_COUNT } PortCoopLongestWait;
typedef enum { PORT_COOP_DAMAGE_NORMAL, PORT_COOP_DAMAGE_10, PORT_COOP_DAMAGE_25, PORT_COOP_DAMAGE_50, PORT_COOP_ENEMY_DAMAGE_COUNT } PortCoopEnemyDamage;
typedef struct {
    uint8_t enemy_health; /* PortCoopEnemyHealth: added for each player on the map after the first */
    uint8_t longest_wait; /* PortCoopLongestWait: a fallen player's, for the friend it watches to be out of a fight */
    uint8_t go_to_friend; /* 1: a player can go to another from the menu */
    uint8_t enemy_damage; /* PortCoopEnemyDamage: added for each player on the map after the first */
} PortCoopRules;
/* This room's; outside one, those this player would host with */
void port_coop_rules(PortCoopRules *rules);

/* ---- The player menu ---- */
int port_coop_available(void);
typedef enum { PORT_COOP_OFF, PORT_COOP_STARTING /* or its connection is being made again */, PORT_COOP_IN_ROOM } PortCoopState;
PortCoopState port_coop_state(void);
int port_coop_hosting(void);
/* Asked for here, done by the game once it is in play */
void port_coop_ask_host(void); /* a public room or a private one, by the settings */
int port_coop_public(void);    /* this room is listed; outside one, the one this player would host would be */
void port_coop_ask_join(const char *code); /* in either case, spaces and dashes left out */
void port_coop_ask_leave(void);
int port_coop_code_valid(const char *code);
int port_coop_code_own(const char *code); /* of the last room this player hosted */
const char *port_coop_code(void);   /* this room's, "" outside one; until the next call on the same thread */
const char *port_coop_status(void); /* a line of words for the menu; the same */
/* This room as it may be shown to who is not in it (port/discord/) */
typedef struct {
    uint64_t room;     /* tells one room from another, and says nothing of its code */
    int players, most; /* this one too */
    int open;          /* this player hosts it, and it has a place left: its code may be handed on */
} PortCoopParty;
int port_coop_party(PortCoopParty *out); /* 0: in no room */
/* The n-th other player's name, 0 when there is none; the host can send it away */
int port_coop_player_name(int n, char *name, size_t size);
/* Each player's colour, the same on every screen: its name over its head and in the party display, and the mark on what it
   wears. Of four that the colour-blind can tell apart, by who came when */
typedef struct {
    uint8_t red, green, blue;
} PortCoopColour;
PortCoopColour port_coop_player_colour(int n); /* the n-th other player's; white: none, or not known yet */
void port_coop_ask_send_away(int n); /* and not let in to this room again */

/* The public rooms this player can find. The list is kept while port_coop_want_rooms is called, each frame it is shown. */
typedef enum { PORT_COOP_ROOMS_LOADING, PORT_COOP_ROOMS_LISTED, PORT_COOP_ROOMS_FAILED } PortCoopRooms;
PortCoopRooms port_coop_want_rooms(void);
void port_coop_retry_rooms(void); /* after FAILED */
#define PORT_COOP_ROOMS_MOST 12
typedef struct {
    char code[16];
    char host[20];
    char where[64]; /* the host's map; "": not known */
    int players, most;
    int rules_known;
    PortCoopRules rules;
} PortCoopPublicRoom;
/* The n-th, which stays the n-th while it is listed; 0: there is none */
int port_coop_public_room(int n, PortCoopPublicRoom *out);

/* The n-th other player is to be gone to, when the game can */
void port_coop_ask_visit(int n);

/* ---- Over the game: the party display and a fallen player's line (port/ui/player_ui.cpp) ---- */
typedef enum { PORT_COOP_FRIEND_UP, PORT_COOP_FRIEND_DOWN, PORT_COOP_FRIEND_SILENT } PortCoopFriendState;
typedef struct {
    char name[64];
    char where[64]; /* its map's name; "" on this player's own */
    PortCoopColour colour;
    uint8_t health; /* hundredths */
    PortCoopFriendState state;
} PortCoopFriend;
/* The n-th friend as the party display shows it; 0: there is none, or nothing is to be shown now */
int port_coop_friend(int n, PortCoopFriend *out);
typedef enum { PORT_COOP_STANDING, PORT_COOP_WATCHING, PORT_COOP_ALL_DOWN } PortCoopFall;
/* `name`: who is watched; `next_button`: the PS2's (libpad's bit) that moves to the next friend, 0 when there is no other */
PortCoopFall port_coop_fall(char *name, size_t size, unsigned int *next_button);

/* ---- The game ---- */
typedef struct {
    uint8_t map; /* MapSlot.tag */
    float place[3]; /* in the map's own coordinates */
    float heading;
} PortCoopPlace;

#define PORT_COOP_ACT_DOWN 4 /* COOP_ACT_DOWN (game/coop_pose.h): the one act the room itself looks at */
#define PORT_COOP_NO_FRAME 255
typedef struct {
    PortCoopPlace at;
    uint8_t act, act_count, hurt; /* CoopAct (game/coop_pose.h) */
    uint8_t act_frame;            /* of its weapon's motion; PORT_COOP_NO_FRAME: none to tell */
    float look;                   /* radians up */
    uint8_t health;               /* hundredths */
    uint8_t fighting;             /* a hit taken or dealt lately, or a creature after it */
    uint8_t worn[6];              /* weapon, shield, head, body, arms, legs: PlayerState's numbers */
    uint32_t told_ms; /* by the vblanks, which the game walks by */
} PortCoopPose;

typedef struct {
    uint8_t spawn, type, motion, motion_count;
    uint16_t hit_points, distance;
    float place[3], heading;
} PortCoopCreature;

/* A creature's shot: `magic` is its row of the magic table, `place` in the map's own coordinates, the angles in radians */
typedef struct {
    uint8_t map, spawn, type, magic;
    float place[3], heading, pitch;
} PortCoopShot;

/* A player's spell, its weapon's, or its arrow: `magic` is the row of the magic table, 1 to PORT_COOP_CAST_MAGICS - 1; `strength` how
   far its bow was drawn, to 5000. `told_ms` as the pose's */
#define PORT_COOP_CAST_MAGICS 128
typedef struct {
    uint32_t told_ms;
    uint8_t map, magic;
    uint16_t strength;
    float place[3], heading, pitch;
} PortCoopCast;

typedef enum { PORT_COOP_STATE, PORT_COOP_COUNTS, PORT_COOP_DROPPED_ITEMS, PORT_COOP_TRIGGER_ITEMS, PORT_COOP_TOTALS,
               PORT_COOP_SPELL_LEVELS, PORT_COOP_GEAR } PortCoopRegionKind;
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
typedef enum { PORT_COOP_WAIT_NONE, PORT_COOP_WAIT_EVENT, PORT_COOP_WAIT_GAME } PortCoopWait;
void port_coop_cannot_open_yet(PortCoopWait why); /* asked for, and put off: an event is under way, or no game is in play */
void port_coop_close(const char *why); /* OWN_WORD, told to the player; NULL: nothing to tell */

typedef enum {
    PORT_COOP_STAGE_NONE,
    PORT_COOP_STAGE_WAITING,
    PORT_COOP_STAGE_ARRIVING,
    PORT_COOP_STAGE_PLAYING,
    PORT_COOP_STAGE_REJOINING, /* the connection was lost, and is tried again for two minutes: then PLAYING (a host),
                                  ARRIVING (a guest), or OVER */
    PORT_COOP_STAGE_OVER
} PortCoopStage;
PortCoopStage port_coop_stage(void);
/* A guest whose connection was lost: its game stands still until it is back or gives up, since what it did meanwhile would be
   lost. Whoever holds it goes on calling port_coop_poll(0) (port/platform/kernel.c) */
int port_coop_holds_game(void);

/* What the network brought. The shared world changes only with `may_change_world`; 1 when it did. */
int port_coop_poll(int may_change_world);
void port_coop_share(const PortCoopRegion *regions, int count);
int port_coop_shared(void);
void port_coop_stand(const PortCoopPlace *place); /* the host's, where guests arrive */
uint32_t port_coop_arrival(PortCoopPlace *place);  /* a guest's; the host's world's number */
/* 1: this player was in this world when its connection broke, and the party has not gone back to a save since: it arrives where
   it stood, not at `place` */
int port_coop_arrival_stays(void);
void port_coop_arrived(void);

void port_coop_tell_pose(const PortCoopPose *pose);
void port_coop_tell_creatures(uint8_t map, const PortCoopCreature *creatures, int count);
void port_coop_tell_hit(uint8_t map, uint8_t spawn, uint8_t type, int damage);
void port_coop_tell_shot(const PortCoopShot *shot);
void port_coop_tell_cast(const PortCoopCast *cast);
void port_coop_tell_world(void);
void port_coop_ask_save(void); /* a guest at a save point */
void port_coop_tell_saved(void); /* the host: its game was saved just now */
void port_coop_wipe(void);     /* the host: everyone was down */
void port_coop_welcome_all(void);
/* What the displays over the game go by */
typedef struct {
    int hud_shown;
    int map; /* this player's */
    PortCoopFall fall;
    uint64_t watched;         /* a peer */
    unsigned int next_button; /* as port_coop_fall's */
} PortCoopView;
void port_coop_tell_view(const PortCoopView *view);
int port_coop_take_visit(uint64_t *peer); /* 1: the menu asked to go to this player */
int port_coop_take_save(void);
int port_coop_take_saved(void); /* a guest: the host's game was saved */
int port_coop_take_wipe(void);
int port_coop_next_hit(uint8_t *map, uint8_t *spawn, uint8_t *type, int *damage);
int port_coop_next_shot(PortCoopShot *shot);
int port_coop_next_cast(PortCoopCast *cast, uint64_t *peer); /* due now, and whose (port_coop_player) */
/* What a player did to the pack they all share, for the others to read: so many of an item, or (item 0) gold found */
typedef enum { PORT_COOP_FOUND, PORT_COOP_BOUGHT, PORT_COOP_SOLD, PORT_COOP_NEWS_COUNT } PortCoopNewsKind;
typedef struct {
    PortCoopNewsKind what;
    int item, count, gold;
    char name[64]; /* who did it; this player's own news needs none */
} PortCoopNews;
void port_coop_tell_news(const PortCoopNews *news);
int port_coop_next_news(PortCoopNews *news);

/* The gear there is one of in the party's pack, which one player at a time has on. By item number: weapon, shield, helm, armor,
   gauntlets, boots, ring, bracelet, amulet; 0: nothing there */
#define PORT_COOP_GEAR_SLOTS 9
void port_coop_wear(const uint16_t gear[PORT_COOP_GEAR_SLOTS]); /* all this player has on; cheap when nothing changed */
/* 1: another player has this on, by the host's word, and `name` (when not NULL) is who. Menus can ask: it is as of now */
int port_coop_worn_by_another(int item, char *name, size_t size);
/* 1: in a room, and `colour` is the wearer's: who by the host's word has the item on, else this player */
int port_coop_wearer_colour(int item, PortCoopColour *colour);

/* The n-th other player as it is shown now (0: none, or not seen lately: `peer` is then 0 only when there is none); `peer` tells players apart, never 0 */
int port_coop_player(int n, PortCoopPose *pose, uint64_t *peer);
int port_coop_player_count(void);
/* 1: another player's machine runs this creature; `creature` is what it last said of it */
int port_coop_creature(uint8_t map, uint8_t spawn, uint16_t distance, PortCoopCreature *creature);

/* What a guest had on in one host's world, for when it comes back: <data folder>/coop/character-<world>.bin. Read: 1 when all `size` bytes were. */
int port_coop_kept_read(uint32_t world, void *bytes, size_t size);
void port_coop_kept_write(uint32_t world, const void *bytes, size_t size);

#ifdef __cplusplus
}
#endif
#endif
