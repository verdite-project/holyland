/* (coop.h) */
#include "coop.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arrow_path.h"
#include "coop_body.h"
#include "coop_fallen.h"
#include "coop_last_boss.h"
#include "coop_lying.h"
#include "coop_pack.h"
#include "coop_places.h"
#include "coop_pose.h"
#include "coop_rules.h"
#include "coop_shots.h"
#include "entity/entity_ai.h"
#include "entity/entity_ai_handlers.h"
#include "entity/entity_events.h"
#include "gfx/screen.h"
#include "hud_packet.h"
#include "item/gold.h"
#include "item/item.h"
#include "map/map.h"
#include "map_object/map_object.h"
#include "model/motion.h"
#include "player/player.h"
#include "port/automap.h"
#include "port/coop.h"
#include "port/own_text.h"
#include "port/platform.h"
#include "port/player_ui.h"
#include "port/quicksave.h"
#include "port/settings.h"
#include "port/teleport.h"
#include "quicksave.h"

#define PI 3.14159265f
#define HUD_SCREEN_X 1728.0f /* the HUD's 640 x 448 on the GS's screen (game/hud_packet.h) */
#define HUD_SCREEN_Y 1824.0f
#define SPAWNS 0x80
#define MOTIONS 0x20 /* EntityParams.motion_ids */

/* In frames of the game's 60 vblanks a second */
#define POSE_VBLANKS 2
#define CREATURES_VBLANKS 4
#define WORLD_VBLANKS 8
#define CHARACTER_VBLANKS (60 * 30)
#define GUEST_SAVES_APART (60 * 30) /* asked for faster, they would push the host's own out of the history */

#define STILL_THERE_VBLANKS 30 /* in a menu or a load the last pose is told again this often */
#define WIPE_VBLANKS (60 * 5)  /* all down for this long: back to the last save */
#define LOST_MAP_VBLANKS 60    /* the friend watched is on a map not loaded here for this long: it is loaded */
#define FIND_SHOWN_MS 4000
#define VISITS_APART (60 * 30) /* Go to Friend */

#define NOT_NEAR 65000         /* a distance told of a player no creature goes after */
#define MAP_OBJECT_KIND_ITEM_HOLDER 3 /* bones and gravestones (MapObject_MarkEmptied) */
#define KILLS_AT_ONCE 9999      /* (attack.c's, for an attack that kills by chance) */
#define SHOT_REACH 2000.0f     /* a creature's shots start no further from it */
#define CREATURE_JUMP 600.0f   /* further than this from where it is shown: put there, not moved */

extern PlayerState player_state;
extern GameStatus game_status;
extern PlayerItemDef weapon_defs[];
extern DisplayContext *held_item_model_ptr;
extern MapSlot map_slots[2];
extern int current_map_slot;
extern MapLoadState map_load_state;
extern Entity *active_entities_head;
extern EntitySpawnInfo *map_spawn_infos[2];
extern u8 save_image[QUICK_IMAGE_SIZE];
extern f32 world_screen_matrix[16];
extern MapDrawState map_draw_state;
extern PlayerScreenTint player_screen_tint;
extern int recent_damage_frames;
extern u16 pad_state[];
extern u16 attack_button, action_button;

extern u8 map_script_flags[0x2000], story_flags[0x40], entity_group_state[0xC80], story_values[0x400];
extern u8 map_visited_flags[0x10], map_entry_flags[0x8000], map_entry_counters[0x80][0x40];
extern ItemNode *lying_items;
ItemNode *MapItem_Unlink(ItemNode *node);
int Player_CannotCarryItem(int item);
void Player_AddItem(int item);
void MapObject_SpawnHeldItem(MapObject *object);
extern u8 map_item_pickup_counts[0x80][0x40], dropped_item_records[0xA000], map_object_marks[0x5000];
extern TriggerItemRecord trigger_items[TRIGGER_ITEM_RECORD_COUNT];
extern u8 item_counts[ITEM_COUNT];
extern u8 trade_stock_1[ITEM_COUNT], trade_stock_2[ITEM_COUNT], trade_stock_3[ITEM_COUNT], trade_stock_4[ITEM_COUNT],
    trade_stock_5[ITEM_COUNT];
extern u16 spell_experience[6][5];
extern u8 spell_levels[6][5];
extern LevelRecord weapon_level_records[70];
extern LevelRecord worn_item_level_records[160];
extern MapObject map_slot_objects[2][0x200];

char *Model_GetSkinnedBonePoint(char *, s32);
int Collision_FindFloorBelow(f32 reach, void *point_arg);
int Game_GetObjectActive(int map, int entry);
int Game_GetObjectState(int map, int entry);
int Game_GetObjectFlag(int map, int entry, int bit);
void Game_ResetProgress(void);
void Player_ResetForNewGame(void);
void Player_FindMapRecord(void);
void Player_RecomputeStats(void);
void Player_LoadArmModels(void);
void Game_NormalizeStartState(void);
void Ini_Load(int arg);
s32 MapItem_Drop(s32 map, s32 item, s32 priority, f32 *position, f32 floor_y, f32 *offset, f32 *rotation, f32 *scale, u32 order);

/* ---- What this side keeps ---- */

typedef struct {
    u8 shown;       /* another machine runs it now */
    u8 told_motion; /* what the others were last told of its motion */
    u8 motion_count;
    u8 seen_count;  /* what this machine last heard */
    u8 step_mode;   /* flag bits 11 to 13 as the game's update left them */
    u8 fell_elsewhere;
    u16 carry; /* CoopRules_Damage's */
} Puppet;

/* A fallen player's (coop_fallen.h). It lasts through the load of the map the friend it watches is on */
typedef struct {
    int down;
    u32 since, lost_since;  /* in coop.vblanks; lost_since: the map of the one watched is not loaded (0: it is) */
    uint64_t watched;       /* 0: all are down */
    PortCoopPlace body;     /* where it fell */
} Fallen;

static struct {
    int playing;              /* in the room's world */
    int restart_expected;     /* the session about to start is co-op's own */
    int arriving;             /* the host's world is loading */
    int returning_from_wipe;
    int guest;                /* in another's world; 0: a host, or in no room */
    int at_title;             /* no game is in play */
    u8 *own_game;             /* a guest's, set aside; NULL: it came from the title screen */
    u8 *last_save;            /* the host's, which a party that is all down goes back to */
    u32 world;                /* the host's world's number */
    u32 vblanks, pose_at, creatures_at, world_at, character_at, trace_at, traced_objects, saved_at;
    int save_due;             /* the host: a guest stood at a save point */
    int kept_before;          /* the host: its game as it was before this room is kept */
    u8 act, act_count;
    s32 last_magic, last_hp, hurt_frames;
    u8 last_step, last_bounced; /* PlayerState's item_action_step and weapon_bounced */
    Fallen fallen;
    u32 fought_at;            /* a hit taken or dealt; 0: none yet */
    uint64_t visit;           /* Go to Friend: to be gone to, once in play */
    u32 visited_at;
    PortCoopPose told;        /* this player's last pose */
    Puppet puppets[2][SPAWNS];
} coop;

_Static_assert(COOP_ACT_DOWN == PORT_COOP_ACT_DOWN, "the room looks at this act");

static int in_room(void) {
    return coop.playing && port_coop_stage() == PORT_COOP_STAGE_PLAYING;
}

/* ---- The shared world and a guest's character ---- */

/* `pack`: a guest's own, which it had here before; NULL: what the game now has. What any player finds is everyone's, so the
   marks of what is taken are shared, and the packs are not (coop_pack.h). */
static void share_world(const CoopPack *pack) {
    PortCoopRegion regions[32] = {
        {map_script_flags, sizeof(map_script_flags), PORT_COOP_STATE},
        {story_flags, sizeof(story_flags), PORT_COOP_STATE},
        {entity_group_state, sizeof(entity_group_state), PORT_COOP_STATE},
        {story_values, sizeof(story_values), PORT_COOP_STATE},
        {map_visited_flags, sizeof(map_visited_flags), PORT_COOP_STATE},
        {map_entry_counters, sizeof(map_entry_counters), PORT_COOP_STATE},
        {trigger_items, sizeof(trigger_items), PORT_COOP_TRIGGER_ITEMS},
        {map_entry_flags, sizeof(map_entry_flags), PORT_COOP_STATE},
        {map_item_pickup_counts, sizeof(map_item_pickup_counts), PORT_COOP_STATE},
        {map_object_marks, sizeof(map_object_marks), PORT_COOP_STATE},
        {dropped_item_records, sizeof(dropped_item_records), PORT_COOP_DROPPED_ITEMS},
    };
    int count = 0;

    while (regions[count].bytes != NULL) {
        count++;
    }
    CoopPack_Begin();
    if (pack != NULL) {
        CoopPack_Put(pack);
    }
    count += CoopPack_Regions(&regions[count]);
    port_coop_share(regions, count);
    if (coop.guest) {
        CoopPack_CatchUp();
    }
}

/* A character: PlayerState's saved fields but for the place and the gold, and the levels of its magic and gear */
typedef struct {
    s32 magic;
    s32 hp_base, mp_base, power_base, magic_base;
    u8 weapon, equipped_magic, equipment[8];
    s32 experience, level, hp_now, mp_now, weapon_use_count, magic_use_count;
    u16 spell_experience[6][5];
    u8 spell_levels[6][5];
    LevelRecord weapons[70];
    LevelRecord worn[160];
} Character;
#define CHARACTER_MAGIC 0x31434648

static Character saved_character; /* a guest's, as of the host's last save; not valid: it is new */
static CoopPack saved_pack;       /* its own pack then (coop_pack.h) */

static void read_character(Character *to) {
    memset(to, 0, sizeof(*to));
    to->magic = CHARACTER_MAGIC;
    to->hp_base = player_state.hp_base;
    to->mp_base = player_state.mp_base;
    to->power_base = player_state.power_base;
    to->magic_base = player_state.magic_base;
    to->weapon = player_state.weapon;
    to->equipped_magic = player_state.equipped_magic;
    memcpy(to->equipment, player_state.equipment, sizeof(to->equipment));
    to->experience = player_state.experience;
    to->level = player_state.level;
    to->hp_now = player_state.hp_now;
    to->mp_now = player_state.mp_now;
    to->weapon_use_count = player_state.weapon_use_count;
    to->magic_use_count = player_state.magic_use_count;
    memcpy(to->spell_experience, spell_experience, sizeof(to->spell_experience));
    memcpy(to->spell_levels, spell_levels, sizeof(to->spell_levels));
    memcpy(to->weapons, weapon_level_records, sizeof(to->weapons));
    memcpy(to->worn, worn_item_level_records, sizeof(to->worn));
}

static int within(s32 value, s32 least, s32 most) {
    return value >= least && value <= most;
}

static int character_valid(const Character *c) {
    CoopWorn worn = {c->weapon, c->equipment[EQUIP_SHIELD], c->equipment[EQUIP_HELM], c->equipment[EQUIP_ARMOR],
                     c->equipment[EQUIP_GAUNTLET], c->equipment[EQUIP_BOOT]};
    int i;

    for (i = 0; i < 8; i++) {
        if (c->equipment[i] >= ITEM_COUNT - ITEM_WORN_FIRST) {
            return 0;
        }
    }
    return c->magic == CHARACTER_MAGIC && CoopWorn_Valid(&worn) && c->equipped_magic < 0x60 && within(c->level, 1, 99) &&
           within(c->experience, 0, 999999) && within(c->hp_base, 1, 9999) && within(c->mp_base, 0, 9999) &&
           within(c->power_base, 0, 9999) && within(c->magic_base, 0, 9999) && within(c->hp_now, 0, 9999) &&
           within(c->mp_now, 0, 9999);
}

/* The character put on the new one the game just made; what it wore that it no longer has stays off */
static void put_character(const Character *from) {
    int i;

    player_state.hp_base = from->hp_base;
    player_state.mp_base = from->mp_base;
    player_state.power_base = from->power_base;
    player_state.magic_base = from->magic_base;
    if (item_counts[ITEM_WEAPON_FIRST + from->weapon] != 0) {
        player_state.weapon = from->weapon;
    }
    for (i = 0; i < 8; i++) {
        if (item_counts[ITEM_WORN_FIRST + from->equipment[i]] != 0) {
            player_state.equipment[i] = from->equipment[i];
        }
    }
    player_state.equipped_magic = from->equipped_magic;
    player_state.experience = from->experience;
    player_state.level = from->level;
    player_state.hp_now = from->hp_now > 0 ? from->hp_now : 1;
    player_state.mp_now = from->mp_now;
    player_state.weapon_use_count = from->weapon_use_count;
    player_state.magic_use_count = from->magic_use_count;
    memcpy(spell_experience, from->spell_experience, sizeof(from->spell_experience));
    memcpy(spell_levels, from->spell_levels, sizeof(from->spell_levels));
    memcpy(weapon_level_records, from->weapons, sizeof(from->weapons));
    memcpy(worn_item_level_records, from->worn, sizeof(from->worn));
}

/* A guest's, as of the host's save */
static void note_saved(void) {
    read_character(&saved_character);
    CoopPack_Read(&saved_pack);
}

static void keep_character(void) {
    static Character character;
    static CoopPack pack;

    if (coop.guest && in_room()) {
        read_character(&character);
        port_coop_kept_write(PORT_COOP_KEPT_CHARACTER, coop.world, &character, sizeof(character));
        CoopPack_Read(&pack);
        port_coop_kept_write(PORT_COOP_KEPT_PACK, coop.world, &pack, sizeof(pack));
    }
}

/* ---- Coming and going ---- */

static void restart_from(const u8 *image) {
    coop.restart_expected = 1;
    Quick_RestartFrom(image);
}

static void forget_room(void) {
    free(coop.last_save);
    coop.last_save = NULL;
    coop.playing = coop.arriving = coop.returning_from_wipe = coop.save_due = coop.kept_before = coop.guest = 0;
    memset(&coop.fallen, 0, sizeof(coop.fallen));
    coop.visit = 0;
    coop.visited_at = coop.fought_at = 0;
    memset(coop.puppets, 0, sizeof(coop.puppets));
    CoopBodies_HideAll();
}

/* Out of play with no game to start again from: main runs the title screen */
static void leave_for_title(void) {
    port_event("co-op: to the title screen");
    player_state.death_timer = 0;
    game_status.bits10 = 0;
    game_status.bit9 = 1;
}

/* Out of the room; a guest's own game comes back, or the title screen it came from */
static void go_home(const char *why) {
    u8 *own_game = coop.own_game;
    int to_title = coop.guest && own_game == NULL && !coop.at_title;

    keep_character();
    port_coop_close(why);
    coop.own_game = NULL;
    forget_room();
    if (own_game != NULL) {
        restart_from(own_game);
        free(own_game);
    } else if (to_title) {
        leave_for_title();
    }
}

static int keep_image(u8 **image) {
    if (*image == NULL) {
        *image = malloc(QUICK_IMAGE_SIZE);
    }
    if (*image == NULL) {
        return 0;
    }
    Quick_TakeImage(*image);
    return 1;
}

static void open_room(void) {
    if (Coop_WhyNot(1) != NULL || Quick_WhyNotNow() != NULL) {
        port_coop_cannot_open_yet(PORT_COOP_WAIT_EVENT); /* (asked again each frame, until the game is in play) */
        return;
    }
    if (port_coop_hosting()) {
        if (!coop.kept_before) { /* (others change this game from here on) */
            coop.kept_before = 1;
            port_quick_request_save_before_coop();
        }
        port_coop_open();
        if (port_coop_stage() != PORT_COOP_STAGE_NONE && keep_image(&coop.last_save)) {
            MapObject_SaveAllFlags();
            share_world(NULL);
            coop.playing = 1;
        }
        return;
    }
    port_quick_request_save(port_settings.quick_slot); /* (its own game, in case this program ends while away) */
    port_coop_open();
}

/* The host's world put in this game's place: a new character or the one it had here, in the host's world */
static void arrive(void) {
    static Character character;
    static CoopPack pack;
    PortCoopPlace at;
    int known, pack_known;

    coop.world = port_coop_arrival(&at);
    if (!CoopPlace_MapOnDisc(at.map)) {
        go_home(OWN_WORD("The host is on a map this disc does not have."));
        return;
    }
    if (!coop.returning_from_wipe && !coop.at_title && !keep_image(&coop.own_game)) {
        go_home(OWN_WORD("There is not enough memory to join."));
        return;
    }
    coop.guest = 1;
    if (coop.returning_from_wipe) {
        character = saved_character;
        character.hp_now = character.hp_base;
        known = character_valid(&character);
        pack = saved_pack;
        pack_known = CoopPack_Valid(&pack);
    } else {
        known = port_coop_kept_read(PORT_COOP_KEPT_CHARACTER, coop.world, &character, sizeof(character)) && character_valid(&character);
        pack_known = port_coop_kept_read(PORT_COOP_KEPT_PACK, coop.world, &pack, sizeof(pack)) && CoopPack_Valid(&pack);
        memset(&saved_character, 0, sizeof(saved_character));
        memset(&saved_pack, 0, sizeof(saved_pack));
        if (known) { /* (all may fall before it is there) */
            saved_character = character;
        }
        if (pack_known) {
            saved_pack = pack;
        }
    }
    Quick_NoLiveMaps(1); /* (the maps loaded now are the other world's: what is live in them is not to be filed) */
    Game_ResetProgress();
    Player_ResetForNewGame();
    Ini_Load(0x263);
    Game_NormalizeStartState();
    share_world(pack_known ? &pack : NULL); /* (new to this world: the game's starting kit) */
    if (port_coop_stage() == PORT_COOP_STAGE_OVER) {
        Quick_NoLiveMaps(0);
        go_home(NULL);
        return;
    }
    if (known) {
        put_character(&character);
    }
    player_state.position.x = at.place[0];
    player_state.position.y = at.place[1];
    player_state.position.z = at.place[2];
    player_state.rotation.x = player_state.rotation.z = 0.0f;
    player_state.rotation.y = at.heading;
    coop.arriving = 1;
    coop.restart_expected = 1;
    Quick_RestartOnMap(at.map);
    Quick_NoLiveMaps(0);
}

/* The host's part of a wipe: its last save, then everyone let in to it anew */
static void go_back(void) {
    port_coop_wipe();
    coop.returning_from_wipe = 1;
    coop.save_due = 0;
    memset(&coop.fallen, 0, sizeof(coop.fallen));
    restart_from(coop.last_save);
}

static void settle_after_restart(void) {
    if (coop.returning_from_wipe && !coop.guest) {
        share_world(NULL);
        port_coop_welcome_all();
    } else if (coop.arriving) {
        port_coop_arrived();
        coop.playing = 1;
        note_saved();
    }
    coop.arriving = coop.returning_from_wipe = 0;
    memset(&coop.fallen, 0, sizeof(coop.fallen));
    memset(coop.puppets, 0, sizeof(coop.puppets));
}

/* A guest's save point: kept until the host's game can be saved, which a menu, a talk or a fall puts off */
static void save_for_guests(void) {
    if (port_coop_take_save()) {
        coop.save_due = 1;
    }
    if (coop.save_due && (coop.saved_at == 0 || coop.vblanks - coop.saved_at > GUEST_SAVES_APART) && Quick_WhyNotNow() == NULL) {
        coop.save_due = 0;
        coop.saved_at = coop.vblanks;
        port_quick_request_save(port_settings.quick_slot);
    }
}

static void visit_friend(void);

void Coop_PollGame(void) {
    PortCoopRequest request = port_coop_request();

    if (game_status.bit9) {
        return; /* (leaving play already) */
    }
    if (request == PORT_COOP_LEAVE_ROOM || port_coop_stage() == PORT_COOP_STAGE_OVER) {
        if (Quick_WhyNotInPlay() == NULL || !coop.guest || coop.fallen.down) { /* (down, it would wait for ever) */
            go_home(NULL);
        }
        return;
    }
    if (request == PORT_COOP_OPEN_ROOM) {
        open_room();
        return;
    }
    if (coop.arriving || (coop.returning_from_wipe && !coop.guest)) {
        settle_after_restart();
        return;
    }
    if (port_coop_take_saved()) { /* (before a wipe that came with it) */
        note_saved();
        port_player_ui_notice(port_own_text(OWN_WORD("Host's game saved")), 5000);
    }
    if (port_coop_take_wipe()) {
        coop.returning_from_wipe = 1;
    }
    if (port_coop_stage() == PORT_COOP_STAGE_ARRIVING && (Quick_WhyNotInPlay() == NULL || coop.returning_from_wipe)) {
        arrive();
        return;
    }
    if (in_room() && !coop.guest) {
        save_for_guests();
    }
    if (in_room()) {
        visit_friend();
    }
}

/* This player's clock, which the others show its steps by */
static u32 told_ms(void) {
    return (u32)((u64)coop.vblanks * 1001 / 60);
}

void Coop_Vblank(void) {
    coop.vblanks++;
    if (coop.playing && coop.told.told_ms != 0 && coop.vblanks - coop.pose_at >= STILL_THERE_VBLANKS) {
        coop.pose_at = coop.vblanks; /* (in a menu, a talk or a load: else the others would take it for gone) */
        coop.told.told_ms = told_ms();
        port_coop_tell_pose(&coop.told);
    }
    port_coop_poll(0);
}

void Coop_SessionStarts(void) {
    if (!coop.restart_expected && (coop.playing || port_coop_stage() != PORT_COOP_STAGE_NONE)) {
        port_coop_close(OWN_WORD("You left the room by starting another game"));
        free(coop.own_game);
        coop.own_game = NULL;
        forget_room();
    }
    coop.restart_expected = coop.at_title = 0;
}

int Coop_PollTitle(void) {
    PortCoopRequest request = port_coop_request();
    PortCoopStage stage = port_coop_stage();

    coop.at_title = 1;
    if (request == PORT_COOP_LEAVE_ROOM || stage == PORT_COOP_STAGE_OVER) {
        go_home(NULL);
    } else if (request == PORT_COOP_OPEN_ROOM) {
        if (port_coop_hosting()) {
            port_coop_cannot_open_yet(PORT_COOP_WAIT_GAME);
        } else {
            port_coop_open();
        }
    } else if (stage == PORT_COOP_STAGE_ARRIVING) {
        arrive();
        game_status.bit9 = 0; /* (there is no main loop to leave) */
        return coop.arriving;
    }
    return 0;
}

const char *Coop_WhyNot(int loading) {
    if (port_coop_stage() == PORT_COOP_STAGE_NONE) {
        return NULL;
    }
    if (loading) {
        return OWN_WORD("leave the co-op room first");
    }
    return coop.guest ? OWN_WORD("the host keeps this world's saves") : NULL;
}

int Coop_SaveIsTheHosts(void) {
    if (!coop.guest) {
        return 0;
    }
    port_coop_ask_save();
    keep_character();
    return 1;
}

void Coop_GameSaved(void) {
    if (in_room() && !coop.guest && keep_image(&coop.last_save)) {
        port_coop_tell_saved();
    }
}

/* ---- What this player does, told to the others ---- */

static int shared_creature(const Entity *entity);
static Puppet *puppet_of(const Entity *entity);
static int live(const Entity *entity);

/* What its weapon began to do this frame, by the steps of the game's own handlers of it (Player_SwingWeapon, and for what
   shoots Player_FireProjectile, which draws, then Player_DrawBow, which looses or lowers it); COOP_ACT_COUNT: nothing new */
static int weapon_began(void) {
    enum { STEP_NONE, STEP_DRAWN, STEP_LOOSED, STEP_LOOSED_ON, STEP_LOWERED };
    int step = player_state.item_action_step, before = coop.last_step, bounced = player_state.weapon_bounced && !coop.last_bounced;

    coop.last_step = (u8)step;
    coop.last_bounced = player_state.weapon_bounced;
    if (weapon_defs[player_state.weapon].action_handler_index != 2) {
        if (step != 0 && before == 0) {
            return COOP_ACT_ATTACK;
        }
        return step != 0 && bounced ? COOP_ACT_RECOIL : COOP_ACT_COUNT;
    }
    if (step == before) {
        return COOP_ACT_COUNT;
    }
    switch (step) {
    case STEP_DRAWN: return COOP_ACT_AIM;
    case STEP_LOOSED: return COOP_ACT_LOOSE;
    case STEP_LOWERED: return COOP_ACT_NONE;
    default: return COOP_ACT_COUNT;
    }
}

/* What it does now, but for walking, which its place tells. A spell is told by the gauge it empties; one a sword casts is
   part of its swing */
static void watch_player(void) {
    int cast = coop.last_magic - player_state.magic_gauge > 1000 && player_state.item_action_step == 0, began = weapon_began();

    if (recent_damage_frames != 0) { /* (not poison's or the ground's) */
        coop.fought_at = coop.vblanks;
    }
    if (player_state.hp_now < coop.last_hp) {
        coop.hurt_frames = 6;
    } else if (coop.hurt_frames > 0) {
        coop.hurt_frames--;
    }
    if (player_state.death_timer != 0) {
        coop.act = COOP_ACT_DOWN;
    } else if (began != COOP_ACT_COUNT || cast) {
        coop.act = began != COOP_ACT_COUNT ? (u8)began : COOP_ACT_CAST;
        coop.act_count++;
    } else if (coop.act == COOP_ACT_DOWN) {
        coop.act = COOP_ACT_NONE; /* (a swing stays told: it is played once) */
    }
    coop.last_magic = player_state.magic_gauge;
    coop.last_hp = player_state.hp_now;
}

/* how far its swing's motion is, which stands still while a sword casts its magic */
static u8 swing_frame(void) {
    const ModelInstance *weapon = (const ModelInstance *)held_item_model_ptr;
    s16 frame;

    if (coop.act != COOP_ACT_ATTACK || player_state.item_action_step == 0 || weapon == NULL) {
        return PORT_COOP_NO_FRAME;
    }
    frame = MODEL_CHANNEL(weapon)->frame;
    return frame >= 0 && frame < PORT_COOP_NO_FRAME ? (u8)frame : PORT_COOP_NO_FRAME;
}

static f32 wrapped(f32 angle) {
    return remainderf(angle, 2.0f * PI);
}

/* An enemy that has noticed this player, of those this machine runs: another's is after another */
static int chased(void) {
    const Entity *entity;

    for (entity = active_entities_head; entity != NULL; entity = entity->next) {
        if (shared_creature(entity) && live(entity) && !puppet_of(entity)->shown && (entity->flags & ENTITY_FLAG_PLAYER_NOTICED)) {
            return 1;
        }
    }
    return 0;
}

static int fighting(void) {
    return (coop.fought_at != 0 && coop.vblanks - coop.fought_at < COOP_CALM_VBLANKS) || chased();
}

static void tell_pose(void) {
    PortCoopPose pose = {{0}};
    s32 most = player_state.hp_max > 0 ? player_state.hp_max : 1;
    s32 health = player_state.hp_now * 100 / most;

    pose.told_ms = told_ms();
    pose.at.map = map_slots[current_map_slot].tag;
    CoopPlace_ToMap(current_map_slot, (const f32 *)&player_state.position, pose.at.place);
    pose.at.heading = wrapped(player_state.rotation.y);
    pose.act = coop.act;
    pose.act_count = coop.act_count;
    pose.act_frame = swing_frame();
    pose.look = player_state.rotation.x;
    pose.hurt = coop.hurt_frames > 0;
    pose.health = (u8)(health < 0 ? 0 : health > 100 ? 100 : health);
    pose.worn[0] = player_state.weapon;
    pose.worn[1] = player_state.equipment[EQUIP_SHIELD];
    pose.worn[2] = player_state.equipment[EQUIP_HELM];
    pose.worn[3] = player_state.equipment[EQUIP_ARMOR];
    pose.worn[4] = player_state.equipment[EQUIP_GAUNTLET];
    pose.worn[5] = player_state.equipment[EQUIP_BOOT];
    pose.fighting = fighting();
    port_coop_stand(&pose.at); /* (fallen: the friend's it watches) */
    if (coop.fallen.down) {
        pose.at = coop.fallen.body;
        pose.look = 0.0f;
    }
    port_coop_tell_pose(&pose);
    coop.told = pose;
}

static void show_others(void) {
    int n;

    for (n = 0; n < COOP_BODIES; n++) {
        PortCoopPose from;
        CoopBodyPose pose = {{0}};
        uint64_t peer;
        int slot;

        if (!port_coop_player(n, &from, &peer) || (coop.fallen.down && peer == coop.fallen.watched)) {
            continue;
        }
        slot = CoopPlace_SlotOfMap(from.at.map);
        if (slot < 0) {
            CoopBody_Hide(n);
            continue;
        }
        CoopPlace_ToWorld(slot, from.at.place, pose.position);
        pose.heading = from.at.heading;
        pose.worn = (CoopWorn){from.worn[0], from.worn[1], from.worn[2], from.worn[3], from.worn[4], from.worn[5]};
        pose.act = from.act;
        pose.act_count = from.act_count;
        pose.act_frame = from.act_frame == PORT_COOP_NO_FRAME ? COOP_FRAME_NOT_TOLD : (f32)from.act_frame;
        pose.look = from.look;
        pose.flash = from.hurt;
        CoopBody_Show(n, &pose);
    }
    CoopBodies_Update();
}

/* KF4_COOP_TRACE=1: the log says what this machine has and does */
static int tracing(void) {
    static int on = -1;

    if (on < 0) {
        on = getenv("KF4_COOP_TRACE") != NULL;
    }
    return on;
}

/* ---- The creatures ---- */

/* The people of the story and what cannot be hit are run by each machine */
static int shared_creature(const Entity *entity) {
    return entity->update_func != NULL && entity->spawn_index < SPAWNS && entity->group_id < 2 && entity->params->hit_points != 0 &&
           (CoopLastBoss_Is(entity) || !(entity->flags & (ENTITY_FLAG_NOT_TARGETABLE | ENTITY_FLAG_40000)));
}

static int hits_or_points_left(const Entity *entity) {
    return CoopLastBoss_Is(entity) ? CoopLastBoss_Left() : entity->hit_points;
}

static Puppet *puppet_of(const Entity *entity) {
    return &coop.puppets[(int)entity->group_id][entity->spawn_index];
}

static u16 whole_distance(const Entity *entity) {
    f32 distance = CoopPlace_Distance(entity->model->position, (const f32 *)&player_state.position);

    if (coop.fallen.down) {
        return NOT_NEAR;
    }
    return (u16)(distance < NOT_NEAR ? distance : NOT_NEAR);
}

static int live(const Entity *entity) {
    return (entity->flags & ENTITY_FLAG_LIVE) && !(entity->flags & ENTITY_FLAG_DYING_MASK) && hits_or_points_left(entity) != 0;
}

/* Its machine's word is the game's own again: as its update left it */
static void take_back(Entity *entity, Puppet *puppet) {
    if (puppet->shown) {
        ENTITY_FLAG_BITS(entity)->bits11 = puppet->step_mode;
        puppet->shown = 0;
        if ((entity->busy_flags & ENTITY_BUSY_DORMANT) && entity->ai_state.dormant == (void (*)(void))EntityAi_Dormant &&
            entity->animation_index != 1) {
            entity->action_step = 3; /* it woke elsewhere: it does not rise again here */
        }
    }
}

static void place_puppet(Entity *entity, const PortCoopCreature *now) {
    f32 place[3], *at = entity->model->position;
    int i;

    CoopPlace_ToWorld(entity->group_id, now->place, place);
    for (i = 0; i < 3; i++) {
        at[i] = CoopPlace_Distance(place, at) > CREATURE_JUMP ? place[i] : at[i] + (place[i] - at[i]) * 0.35f;
    }
    entity->model->rotation[1] = wrapped(entity->model->rotation[1] + wrapped(now->heading - entity->model->rotation[1]) * 0.35f);
}

static void animate_puppet(Entity *entity, Puppet *puppet, const PortCoopCreature *now) {
    if (now->motion < MOTIONS && (now->motion_count != puppet->seen_count || now->motion != (u8)entity->animation_index)) {
        puppet->seen_count = now->motion_count;
        Motion_Start(entity, now->motion, 0, 5, 1);
    }
    entity->flags |= ENTITY_FLAG_ANIMATES;
    entity->flags &= ~(u64)(ENTITY_FLAG_MOTION_STEP_MODE_MASK | ENTITY_FLAG_LOOK_AT_TARGET);
    if (entity->ai_state.animate != NULL) {
        ((void (*)(Entity *))entity->ai_state.animate)(entity);
    }
    entity->knockback_speed = 0.0f;
    ENTITY_FLAG_BITS(entity)->bits36 = 0;
}

int Coop_Appears(Entity *entity) {
    PortCoopCreature now;

    if (!in_room() || !shared_creature(entity) ||
        !port_coop_creature(map_slots[(int)entity->group_id].tag, entity->spawn_index, 0xFFFF, &now) || now.hit_points == 0 ||
        now.type != (u8)entity->spawn_info->type_id) {
        return 0;
    }
    CoopPlace_ToWorld(entity->group_id, now.place, entity->model->position);
    return 1;
}

int Coop_RunsElsewhere(Entity *entity) {
    PortCoopCreature now;
    Puppet *puppet;

    if (!in_room() || !shared_creature(entity)) {
        return 0;
    }
    puppet = puppet_of(entity);
    if (!live(entity) || !port_coop_creature(map_slots[(int)entity->group_id].tag, entity->spawn_index, whole_distance(entity), &now) ||
        now.type != (u8)entity->spawn_info->type_id) {
        take_back(entity, puppet);
        return 0;
    }
    if (now.hit_points == 0) { /* it fell there: it dies here too, by the game's own code */
        take_back(entity, puppet);
        puppet->fell_elsewhere = 1;
        if (CoopLastBoss_Is(entity)) {
            CoopLastBoss_Fall(entity, now.motion);
            return 0;
        }
        entity->hit_points = 0;
        ENTITY_FLAG_HIT_BITS(entity)->hit_source = coop.fallen.down ? 0 : 1; /* (its experience; the fallen get none) */
        return 0;
    }
    if (!puppet->shown) {
        puppet->shown = 1;
        puppet->step_mode = ENTITY_FLAG_BITS(entity)->bits11;
    }
    puppet->fell_elsewhere = 0;
    if (CoopLastBoss_Is(entity)) {
        CoopLastBoss_Show(entity, now.hit_points);
    } else {
        entity->hit_points = now.hit_points < entity->params->hit_points ? now.hit_points : entity->params->hit_points;
    }
    place_puppet(entity, &now);
    animate_puppet(entity, puppet, &now);
    return 1;
}

static int players_on(int map) {
    int count = map_slots[current_map_slot].tag == map && !coop.fallen.down, n;

    for (n = 0; n < PORT_COOP_OTHERS; n++) {
        PortCoopPose pose;
        uint64_t peer;

        count += port_coop_player(n, &pose, &peer) && pose.at.map == map && pose.act != COOP_ACT_DOWN;
    }
    return count;
}

/* A hit taken off a creature this machine runs, by the room's Enemy Health */
static void take_damage(Entity *entity, int damage) {
    PortCoopRules rules;

    port_coop_rules(&rules);
    damage = CoopRules_Damage((PortCoopEnemyHealth)rules.enemy_health, players_on(map_slots[(int)entity->group_id].tag), damage,
                              &puppet_of(entity)->carry);
    entity->hit_points = damage < entity->hit_points ? entity->hit_points - damage : 0;
}

int Coop_HitCreature(Entity *entity, int damage) {
    if (!in_room() || !shared_creature(entity)) {
        return 0;
    }
    coop.fought_at = coop.vblanks;
    if (CoopLastBoss_Is(entity)) {
        damage = CoopLastBoss_OwnHit();
        if (!puppet_of(entity)->shown) {
            return 0; /* (the game counts it) */
        }
    }
    if (!puppet_of(entity)->shown) {
        if (damage >= KILLS_AT_ONCE) {
            return 0;
        }
        take_damage(entity, damage);
        return 1;
    }
    port_coop_tell_hit(map_slots[(int)entity->group_id].tag, entity->spawn_index, (u8)entity->spawn_info->type_id, damage);
    return 1;
}

int Coop_LeavesDrops(const Entity *entity) {
    return !in_room() || !shared_creature(entity) || !puppet_of(entity)->fell_elsewhere;
}

int Coop_RunsItsEnd(const Entity *entity) {
    return !in_room() || !shared_creature(entity) || !puppet_of(entity)->fell_elsewhere || CoopLastBoss_Is(entity);
}

/* The entity the pointer is, of those alive now: a shot's owner may also be the player or a map */
static const Entity *creature_of(const void *owner) {
    const Entity *entity;

    for (entity = active_entities_head; entity != NULL && entity != owner; entity = entity->next) {
    }
    return entity;
}

void Coop_Launched(const Entity *owner, int magic, const f32 place[3], const f32 angles[3]) {
    const Entity *entity;
    PortCoopShot shot;

    entity = in_room() && !CoopShots_Launching() && place != NULL ? creature_of(owner) : NULL;
    if (entity == NULL || !shared_creature(entity) ||
        puppet_of(entity)->shown) {
        return;
    }
    shot.map = map_slots[(int)entity->group_id].tag;
    shot.spawn = entity->spawn_index;
    shot.type = (u8)entity->spawn_info->type_id;
    shot.magic = (u8)magic;
    CoopPlace_ToMap(entity->group_id, place, shot.place);
    shot.pitch = wrapped(angles[0]);
    shot.heading = wrapped(angles[1]);
    port_coop_tell_shot(&shot);
    if (tracing()) {
        port_event("co-op shot %d told by %d", magic, shot.spawn);
    }
}

static Entity *creature_at(int map, int spawn, int type) {
    int slot = CoopPlace_SlotOfMap(map);
    Entity *entity;

    for (entity = slot >= 0 ? active_entities_head : NULL; entity != NULL; entity = entity->next) {
        if (entity->group_id == slot && entity->spawn_index == spawn && (u8)entity->spawn_info->type_id == type) {
            return shared_creature(entity) ? entity : NULL;
        }
    }
    return NULL;
}

/* The others' hits on the creatures this machine runs, as Attack_HitEntity leaves one */
static void take_hits(void) {
    u8 map, spawn, type;
    int damage;

    while (port_coop_next_hit(&map, &spawn, &type, &damage)) {
        Entity *entity = creature_at(map, spawn, type);

        if (entity == NULL || !live(entity) || puppet_of(entity)->shown) {
            continue;
        }
        if (CoopLastBoss_Is(entity)) {
            CoopLastBoss_TakeHit(entity, damage);
            continue;
        }
        if (damage >= KILLS_AT_ONCE) {
            entity->hit_points = 0;
        } else {
            take_damage(entity, damage);
        }
        entity->last_hit_damage = (u16)damage;
        entity->flags |= ENTITY_FLAG_HIT_BY_PLAYER;
        ENTITY_FLAG_HIT_BITS(entity)->hit_strength = damage * 3 < entity->params->hit_points ? 1 : 2;
        ENTITY_FLAG_HIT_BITS(entity)->hit_source = 1;
        entity->knockback_heading = wrapped(entity->model->rotation[1] + PI);
    }
}

/* The shots of the creatures shown here, from near where they are shown */
static void take_shots(void) {
    PortCoopShot shot;

    while (port_coop_next_shot(&shot)) {
        Entity *entity = creature_at(shot.map, shot.spawn, shot.type);
        f32 place[3];

        if (entity == NULL || !live(entity) || !puppet_of(entity)->shown) {
            continue;
        }
        CoopPlace_ToWorld(entity->group_id, shot.place, place);
        if (CoopPlace_Distance(place, entity->model->position) < SHOT_REACH) {
            CoopShots_Launch(entity, shot.magic, place, shot.pitch, shot.heading);
            if (tracing()) {
                port_event("co-op shot %d shown by %d", shot.magic, shot.spawn);
            }
        }
    }
}

static void note_motion(Entity *entity, Puppet *puppet) {
    const ModelChannel *channel = MODEL_CHANNEL(entity->model);

    if (puppet->told_motion != (u8)entity->animation_index || (channel->blend_left != 0 && channel->frame == 0)) {
        puppet->told_motion = (u8)entity->animation_index;
        puppet->motion_count++;
    }
}

static void tell_creatures(void) {
    PortCoopCreature told[SPAWNS];
    int slot;

    for (slot = 0; slot < 2; slot++) {
        Entity *entity;
        int count = 0;

        for (entity = map_slots[slot].loaded ? active_entities_head : NULL; entity != NULL && count < SPAWNS; entity = entity->next) {
            Puppet *puppet;
            PortCoopCreature *to = &told[count];

            if (entity->group_id != slot || !shared_creature(entity) || !(entity->flags & ENTITY_FLAG_LIVE)) {
                continue;
            }
            puppet = puppet_of(entity);
            if (puppet->shown || puppet->fell_elsewhere || ENTITY_FLAG_BITS(entity)->bit30) {
                continue; /* another's, or asleep here (its map record is far away) */
            }
            to->spawn = entity->spawn_index;
            to->type = (u8)entity->spawn_info->type_id;
            to->motion = (u8)(CoopLastBoss_Is(entity) ? CoopLastBoss_ToldMotion(entity) : entity->animation_index);
            to->motion_count = puppet->motion_count;
            to->hit_points = (u16)hits_or_points_left(entity);
            to->distance = whole_distance(entity);
            CoopPlace_ToMap(slot, entity->model->position, to->place);
            to->heading = wrapped(entity->model->rotation[1]);
            count++;
        }
        port_coop_tell_creatures(map_slots[slot].tag, told, count);
    }
}

static void note_motions(void) {
    Entity *entity;

    for (entity = active_entities_head; entity != NULL; entity = entity->next) {
        if (shared_creature(entity)) {
            note_motion(entity, puppet_of(entity));
        }
    }
}

/* ---- The world: what others changed, made so in the maps that are loaded ---- */

static void restart_object(MapObject *object) {
    object->state_flags &= ~MAP_OBJECT_IN_USE;
    MapObject_Activate(object);
}

static void refresh_object(MapObject *object, int tag, int index) {
    int in_use = Game_GetObjectActive(tag, index) != 0, on = Game_GetObjectState(tag, index) != 0;

    MAP_OBJECT_BITS(object)->bit18 = Game_GetObjectFlag(tag, index, 0);
    MAP_OBJECT_BITS(object)->bit19 = Game_GetObjectFlag(tag, index, 1);
    if (in_use != (int)MAP_OBJECT_BITS(object)->bit16) {
        if (in_use) {
            MapObject_Activate(object);
        } else {
            MapObject_Deactivate(object);
            if (object->definition->kind == MAP_OBJECT_KIND_CONTAINER || object->definition->kind == MAP_OBJECT_KIND_ITEM_HOLDER) {
                MapObject_SpawnHeldItem(object); /* (broken by another player: what it held lies there, if no one has it yet) */
            }
        }
        MAP_OBJECT_BITS(object)->bit17 = on;
        return;
    }
    if (on == (int)MAP_OBJECT_BITS(object)->bit17) {
        return;
    }
    /* A door or a switch moves; a chest would hand its gold out again, so it is simply open */
    if (object->definition->kind != MAP_OBJECT_KIND_CHEST) {
        MapObject_Signal(object, on);
    }
    if (on != (int)MAP_OBJECT_BITS(object)->bit17) {
        MAP_OBJECT_BITS(object)->bit17 = on;
        if (in_use) {
            restart_object(object);
        }
    }
}

static void refresh_maps(void) {
    int slot, i;

    for (slot = 0; slot < 2; slot++) {
        if (!map_slots[slot].loaded || !map_objects_started[slot]) {
            continue;
        }
        for (i = 0; i < map_object_counts[slot]; i++) {
            refresh_object(&map_slot_objects[slot][i], map_slots[slot].tag, i);
        }
        CoopLying_Refresh(slot);
    }
}

/* ---- What a player finds, which every other gets one of ---- */

void Coop_Found(int item) {
    if (in_room() && item > 0) {
        port_coop_tell_find(item, 0);
    }
}

void Coop_FoundGold(int amount) {
    if (in_room() && amount > 0) {
        port_coop_tell_find(0, amount);
    }
}

void Coop_TradeStarts(void) {
    if (in_room()) {
        CoopPack_TradeStarts();
    }
}

void Coop_TradeEnds(void) {
    if (in_room()) {
        CoopPack_TradeEnds();
    }
}

static void take_finds(void) {
    PortCoopFind find;

    while (port_coop_next_find(&find)) {
        char name[96], text[200];

        if (find.item != 0 && CoopPack_TakeItem(find.item)) {
            Automap_ItemName(find.item, name, sizeof(name));
            snprintf(text, sizeof(text), port_own_text(OWN_WORD("%s found %s")), find.name, name);
        } else if (find.item == 0 && CoopPack_TakeGold(find.gold)) {
            snprintf(text, sizeof(text), port_own_text(OWN_WORD("%s found %d gold")), find.name, find.gold);
        } else {
            continue;
        }
        port_player_ui_notice(text, FIND_SHOWN_MS);
        if (tracing()) {
            port_event("co-op find: %s", text);
        }
    }
}

/* This machine's changes go out before the others' come in: then what differs from the live maps is theirs */
static void exchange_world(void) {
    int changed;

    MapObject_SaveAllFlags();
    CoopPack_Tell(!coop.guest);
    port_coop_tell_world();
    changed = port_coop_poll(1);
    CoopPack_Hear();
    if (changed) {
        refresh_maps();
    }
    take_finds();
}

int Coop_PlayerNear(const f32 point[3], f32 reach) {
    int n;

    for (n = 0; in_room() && n < PORT_COOP_OTHERS; n++) {
        PortCoopPose pose;
        uint64_t peer;
        f32 at[3];
        int slot;

        slot = port_coop_player(n, &pose, &peer) ? CoopPlace_SlotOfMap(pose.at.map) : -1;
        if (slot >= 0) {
            CoopPlace_ToWorld(slot, pose.at.place, at);
            if (CoopPlace_Distance(at, point) < reach) {
                return 1;
            }
        }
    }
    return 0;
}

/* ---- Down and up again (coop_fallen.h has the rules) ---- */

static int read_party(CoopMember party[PORT_COOP_OTHERS], PortCoopPose poses[PORT_COOP_OTHERS]) {
    int count = 0, n;

    for (n = 0; n < PORT_COOP_OTHERS; n++) {
        CoopMember *member = &party[count];
        uint64_t peer;
        int heard = port_coop_player(n, &poses[count], &peer);

        if (peer == 0) {
            continue;
        }
        memset(member, 0, sizeof(*member));
        member->peer = peer;
        member->heard = heard;
        if (heard) {
            member->down = poses[count].act == COOP_ACT_DOWN;
            member->fighting = poses[count].fighting;
            member->map = poses[count].at.map;
            memcpy(member->place, poses[count].at.place, sizeof(member->place));
        }
        count++;
    }
    return count;
}

static int index_of(const CoopMember *party, int count, uint64_t peer) {
    int i;

    for (i = 0; i < count; i++) {
        if (party[i].peer == peer) {
            return i;
        }
    }
    return -1;
}

static void stand_up(void) {
    player_state.death_timer = 0;
    player_state.hp_now = player_state.hp_max > 1 ? player_state.hp_max / 2 : 1;
    player_state.rotation.x = 0.0f;
    player_state.ground_kills = 0;
    player_state.fall_speed = 0.0f;
    player_state.airborne_start_y = player_state.position.y;
    memset(&coop.fallen, 0, sizeof(coop.fallen));
}

/* This player put on a map that is not the one it is on, by loading it; a fallen one is still down there */
static void load_beside(const PortCoopPose *other) {
    player_state.position.x = other->at.place[0];
    player_state.position.y = other->at.place[1];
    player_state.position.z = other->at.place[2];
    player_state.rotation.y = other->at.heading;
    coop.restart_expected = 1;
    Quick_RestartOnMap(other->at.map);
}

static void go_beside(const PortCoopPose *other) {
    int slot = CoopPlace_SlotOfMap(other->at.map);
    f32 at[4];

    if (slot != current_map_slot) {
        if (CoopPlace_MapOnDisc(other->at.map)) {
            load_beside(other);
        }
        return;
    }
    CoopPlace_ToWorld(slot, other->at.place, at);
    at[3] = 1.0f;
    at[1] -= 50.0f;
    if (Collision_FindFloorBelow(1000.0f, at)) {
        player_state.position.x = at[0];
        player_state.position.z = at[2];
        player_state.position.y = at[1] + 50.0f;
        player_state.fall_speed = 0.0f;
        player_state.airborne_start_y = player_state.position.y;
        Player_FindMapRecord();
    }
}

static void fall_down(void) {
    Fallen *fallen = &coop.fallen;

    memset(fallen, 0, sizeof(*fallen));
    fallen->down = 1;
    fallen->since = coop.vblanks;
    fallen->body.map = map_slots[current_map_slot].tag;
    CoopPlace_ToMap(current_map_slot, (const f32 *)&player_state.position, fallen->body.place);
    fallen->body.heading = remainderf(player_state.rotation.y, 2.0f * PI);
}

/* The view from a friend's eyes: this player is where the friend is, so that the camera, and the maps that load as one
   walks, go with it. Nothing meets this player there: no creature goes after it, and scripts stand still while it is down */
static void look_through(const PortCoopPose *other) {
    int slot = CoopPlace_SlotOfMap(other->at.map);

    if (slot < 0) {
        if (coop.fallen.lost_since == 0) {
            coop.fallen.lost_since = coop.vblanks;
        } else if (coop.vblanks - coop.fallen.lost_since > LOST_MAP_VBLANKS && CoopPlace_MapOnDisc(other->at.map)) {
            coop.fallen.lost_since = 0;
            player_state.hp_now = 1; /* (an image of a player at 0 would start with its death: stay_fallen) */
            load_beside(other);
        }
        return;
    }
    coop.fallen.lost_since = 0;
    CoopPlace_ToWorld(slot, other->at.place, (f32 *)&player_state.position);
    player_state.rotation.x = other->look;
    player_state.rotation.y = other->at.heading;
    player_state.fall_speed = 0.0f;
    player_state.airborne_start_y = player_state.position.y;
}

/* After the load of a friend's map the session starts with everyone alive */
static void stay_fallen(void) {
    if (coop.fallen.down && player_state.death_timer == 0) {
        player_state.hp_now = player_state.hp_bar_level = 0;
        player_state.death_timer = 60; /* (Player_UpdateDying's last) */
    }
}

int Coop_StaysDown(void) {
    CoopMember party[PORT_COOP_OTHERS];
    PortCoopPose poses[PORT_COOP_OTHERS];
    PortCoopRules rules;
    Fallen *fallen = &coop.fallen;
    int count, watched;
    u32 down_for;

    if (coop.playing && !in_room()) {
        fallen->down = 1;
        return coop.guest; /* (its room is ending, and it goes home: Coop_PollGame) */
    }
    if (!in_room() || (port_coop_player_count() == 0 && !coop.guest)) {
        return 0; /* a host by itself: the game's own way */
    }
    if (!fallen->down) {
        fall_down();
    }
    down_for = coop.vblanks - fallen->since;
    count = read_party(party, poses);
    fallen->watched = (pad_state[1] & (attack_button | action_button)) && fallen->watched != 0
                          ? CoopFallen_Next(party, count, fallen->watched)
                          : CoopFallen_Watched(party, count, fallen->watched, fallen->body.map, fallen->body.place);
    watched = index_of(party, count, fallen->watched);
    if (watched < 0) {
        if (!coop.guest && CoopFallen_AllDown(party, count) && down_for > WIPE_VBLANKS) {
            go_back();
        }
        return 1;
    }
    port_coop_rules(&rules);
    if (CoopFallen_Returns(down_for, CoopRules_LongestWaitVblanks((PortCoopLongestWait)rules.longest_wait), party[watched].fighting)) {
        stand_up();
        go_beside(&poses[watched]);
        return 1;
    }
    look_through(&poses[watched]);
    return 1;
}

/* ---- Go to Friend ---- */

static void visit_friend(void) {
    CoopMember party[PORT_COOP_OTHERS];
    PortCoopPose poses[PORT_COOP_OTHERS];
    PortCoopRules rules;
    char text[120];
    uint64_t peer;
    int friend;
    u32 since = coop.vblanks - coop.visited_at;

    if (port_coop_take_visit(&peer)) {
        coop.visit = peer;
    }
    port_coop_rules(&rules);
    if (coop.visit == 0 || Quick_WhyNotInPlay() != NULL || ((player_state.status_bits >> 34) & 1)) {
        return; /* (asked again each frame, until in play and on the ground) */
    }
    friend = index_of(party, read_party(party, poses), coop.visit);
    coop.visit = 0;
    if (!rules.go_to_friend || friend < 0 || !party[friend].heard || party[friend].down) {
        return;
    }
    if (fighting() || party[friend].fighting) {
        port_player_ui_notice(port_own_text(OWN_WORD("Enemies nearby")), 3000);
        return;
    }
    if (coop.visited_at != 0 && since < VISITS_APART) {
        snprintf(text, sizeof(text), port_own_text(OWN_WORD("Available in %d seconds")), (int)((VISITS_APART - since + 59) / 60));
        port_player_ui_notice(text, 3000);
        return;
    }
    coop.visited_at = coop.vblanks;
    port_event("co-op: gone to a friend on map %03d", poses[friend].at.map);
    go_beside(&poses[friend]);
}

/* ---- What the displays over the game go by ---- */

static void tell_view(void) {
    PortCoopView view = {map_draw_state.hud_shown != 0 && game_status.camera_mode == 0, map_slots[current_map_slot].tag,
                         PORT_COOP_STANDING, coop.fallen.watched, attack_button};

    if (coop.fallen.down) {
        view.fall = coop.fallen.watched != 0 ? PORT_COOP_WATCHING : PORT_COOP_ALL_DOWN;
    }
    if (coop.fallen.watched != 0) {
        player_screen_tint.death_fade_tint_alpha = 0; /* (the dark of its own fall, not over the friend's view) */
    }
    port_coop_tell_view(&view);
}

/* ---- KF4_COOP_TRACE=1: each second, what this machine has, to set beside another's log ---- */

static u32 sum_of(const void *bytes, size_t size) {
    const u8 *at = bytes;
    u32 sum = 2166136261u;

    while (size-- > 0) {
        sum = (sum ^ *at++) * 16777619u;
    }
    return sum;
}

/* The script flags that are not as they were at the last trace */
static void trace_scripts(void) {
    static u8 before[sizeof(map_script_flags)];
    char line[400];
    int length = 0, i;

    for (i = 0; i < (int)sizeof(before) && length < (int)sizeof(line) - 20; i++) {
        if (before[i] != map_script_flags[i]) {
            length += snprintf(line + length, sizeof(line) - length, " %x:%d>%d", i, before[i], map_script_flags[i]);
        }
    }
    memcpy(before, map_script_flags, sizeof(before));
    if (length != 0) {
        port_event("co-op scripts:%s", line);
    }
}

/* What lies in this map, and how many of it this player has */
static void trace_lying(void) {
    char line[600];
    int length = 0;
    const ItemNode *node;

    for (node = lying_items; node != NULL && length < (int)sizeof(line) - 30; node = node->next) {
        if ((int)ITEM_NODE_BITS(node)->map == current_map_slot) {
            length += snprintf(line + length, sizeof(line) - length, " %d(%d)", node->item, item_counts[node->item]);
        }
    }
    port_event("co-op lying:%s", length != 0 ? line : " nothing");
}

static void trace(void) {
    const Entity *entity;
    char line[1000];
    int length = 0;

    if (coop.traced_objects != sum_of(map_entry_flags, sizeof(map_entry_flags))) {
        int i;

        coop.traced_objects = sum_of(map_entry_flags, sizeof(map_entry_flags));
        for (i = 0; i < map_object_counts[current_map_slot]; i++) {
            const MapObject *object = &map_slot_objects[current_map_slot][i];

            if (MAP_OBJECT_BITS(object)->bit17) {
                port_event("co-op on: object %d, kind %d", i, object->definition->kind);
            }
        }
    }
    port_event("co-op trace: map %02d hp %d down %d watching %x fighting %d at %.0f %.0f xp %d gold %d pack %08x scripts %08x story %08x groups %08x objects %08x items %08x",
               map_slots[current_map_slot].tag, player_state.hp_now, coop.fallen.down, (unsigned)coop.fallen.watched, fighting(), player_state.position.x, player_state.position.z, player_state.experience, player_state.gold,
               sum_of(item_counts, ITEM_COUNT), sum_of(map_script_flags, sizeof(map_script_flags)),
               sum_of(story_flags, sizeof(story_flags)), sum_of(entity_group_state, sizeof(entity_group_state)),
               sum_of(map_entry_flags, sizeof(map_entry_flags)), sum_of(dropped_item_records, sizeof(dropped_item_records)));
    trace_scripts();
    trace_lying();
    for (entity = active_entities_head; entity != NULL && length < (int)sizeof(line) - 60; entity = entity->next) {
        if (shared_creature(entity)) {
            length += snprintf(line + length, sizeof(line) - length, " %d:%s hp%d (%.0f %.0f)", entity->spawn_index,
                               puppet_of(entity)->shown ? "theirs" : live(entity) ? "ours" : "gone", hits_or_points_left(entity),
                               entity->model->position[0], entity->model->position[2]);
        }
    }
    if (length != 0) {
        port_event("co-op creatures:%s", line);
    }
}

#ifndef KF4_PLAYER_BUILD
/* ---- KF4_COOP_SCRIPT="VBLANK WHAT A B;...": what a test does at a vblank, which a player would take minutes to ----
   hit SPAWN DAMAGE: as Attack_HitEntity; gold N; item ITEM N; count ITEM: to the log; wear WEAPON (and arrows for it); look N: hundredths of a radian up; kill 0: this player falls; object N ON: as its lever; kind K ON: every one of a kind;
   drop ITEM, pile GOLD: before the player; take ITEM: all of them that lie on this map, 0: of every kind; garble N: N bytes of the shared world;
   map N PLACE: this player there (port_teleport_places); save: as at a save point; quick 0: a quick save; xp N; away N: the host sends that player away; goto N; leave */

static void do_scripted(const char *what, int a, int b) {
    if (strcmp(what, "hit") == 0) {
        Entity *entity;

        for (entity = active_entities_head; entity != NULL; entity = entity->next) {
            if (entity->group_id != current_map_slot || entity->spawn_index != a || !live(entity) || Coop_HitCreature(entity, b)) {
                continue;
            }
            if (CoopLastBoss_Is(entity)) {
                CoopLastBoss_TakeHit(entity, CoopLastBoss_OwnHit());
            } else {
                entity->hit_points = b < entity->hit_points ? entity->hit_points - b : 0;
                ENTITY_FLAG_HIT_BITS(entity)->hit_source = 1;
            }
        }
    } else if (strcmp(what, "shoot") == 0) { /* creature a launches magic b */
        static f32 angles[4];
        Entity *entity;

        for (entity = active_entities_head; entity != NULL; entity = entity->next) {
            if (entity->group_id == current_map_slot && entity->spawn_index == a && live(entity) && !puppet_of(entity)->shown) {
                angles[1] = wrapped(entity->model->rotation[1] + PI);
                EntityAi_LaunchShot(entity, b, Model_GetSkinnedBonePoint((char *)entity->model, 0xFF), angles);
            }
        }
    } else if (strcmp(what, "gold") == 0) {
        player_state.gold += a;
    } else if (strcmp(what, "item") == 0 && a > 0 && a < ITEM_COUNT) {
        item_counts[a] = (u8)(item_counts[a] + b);
    } else if (strcmp(what, "count") == 0 && a > 0 && a < ITEM_COUNT) {
        char name[96];

        Automap_ItemName(a, name, sizeof(name));
        port_event("co-op count: %s %d, gold %d", name, item_counts[a], player_state.gold);
    } else if (strcmp(what, "wear") == 0 && a >= 0 && a < ITEM_WORN_FIRST - ITEM_WEAPON_FIRST) {
        item_counts[ITEM_WEAPON_FIRST + a] = 1;
        if (weapon_defs[a].action_handler_index == 2) {
            item_counts[weapon_defs[a].ammo_item_index] = 99;
        }
        player_state.weapon = (u8)a;
        Player_RecomputeStats();
        Player_LoadArmModels();
    } else if (strcmp(what, "look") == 0) {
        player_state.rotation.x = (f32)a * 0.01f;
    } else if (strcmp(what, "kill") == 0) {
        player_state.hp_now = 0;
    } else if (strcmp(what, "object") == 0 && a >= 0 && a < map_object_counts[current_map_slot]) {
        MapObject *object = &map_slot_objects[current_map_slot][a];

        MapObject_Signal(object, b);
        port_event("co-op object %d: kind %x, on %d, in use %d", a, object->definition->kind,
                   (int)MAP_OBJECT_BITS(object)->bit17, (int)MAP_OBJECT_BITS(object)->bit16);
    } else if (strcmp(what, "kind") == 0) {
        int i;

        for (i = 0; i < map_object_counts[current_map_slot]; i++) {
            if (map_slot_objects[current_map_slot][i].definition->kind == a) {
                MapObject_Signal(&map_slot_objects[current_map_slot][i], b);
            }
        }
    } else if (strcmp(what, "drop") == 0 || strcmp(what, "pile") == 0) { /* a little ahead of the player */
        f32 at[4] = {player_state.position.x + sinf(player_state.rotation.y) * 150.0f, player_state.position.y,
                     player_state.position.z + cosf(player_state.rotation.y) * 150.0f, 1.0f};
        f32 none[4] = {0.0f, 0.0f, 0.0f, 1.0f}, whole[4] = {1.0f, 1.0f, 1.0f, 1.0f};

        if (what[0] == 'd') {
            while (a < ITEM_COUNT && !MapItem_Drop(current_map_slot, a, 0, at, at[1], none, none, whole, 0)) {
                a++; /* (only the kinds this map has the models of) */
            }
        } else {
            Gold_Drop((Vector4 *)at, (Vector4 *)none, current_map_slot, a, 0, FALSE, FALSE);
        }
    } else if (strcmp(what, "take") == 0) { /* every item a that lies here, as MapItem_PickupTake; 0: all */
        ItemNode *node, *next;

        for (node = lying_items; node != NULL; node = next) {
            next = node->next;
            if ((int)ITEM_NODE_BITS(node)->map != current_map_slot || (a != 0 && node->item != a) || Player_CannotCarryItem(node->item)) {
                continue;
            }
            Player_AddItem(node->item);
            Coop_Found(node->item);
            if (node->def != NULL && node->def->required_flag != 0) {
                map_item_pickup_counts[map_slots[current_map_slot].tag][node->index]++;
            } else if (node->map_object != NULL) {
                MapObject_MarkEmptied(node->map_object);
            } else if (node->record != NULL) {
                memset(node->record, 0, sizeof(*node->record));
            }
            MapItem_Unlink(node);
        }
    } else if (strcmp(what, "garble") == 0) { /* what a hostile player could send that is well formed
                                                (not dropped_item_records, which are checked on arrival) */
        static u8 *const parts[] = {map_script_flags, story_flags, entity_group_state, story_values, map_entry_flags,
                                    (u8 *)map_entry_counters, (u8 *)map_item_pickup_counts, map_object_marks};
        static const u32 sizes[] = {sizeof(map_script_flags), sizeof(story_flags), sizeof(entity_group_state), sizeof(story_values),
                                    sizeof(map_entry_flags), sizeof(map_entry_counters), sizeof(map_item_pickup_counts),
                                    sizeof(map_object_marks)};
        static u32 random = 1;

        while (a-- > 0) {
            random = random * 1103515245u + 12345u;
            {
                u32 part = (random >> 16) % 8, at;

                random = random * 1103515245u + 12345u;
                at = (random >> 8) % sizes[part];
                random = random * 1103515245u + 12345u;
                parts[part][at] = (u8)(random >> 16);
            }
        }
        refresh_maps(); /* as when another machine sent them */
    } else if (strcmp(what, "map") == 0 && CoopPlace_MapOnDisc(a)) {
        PortTeleportPlace places[PORT_TELEPORT_PLACES];

        if (b < port_teleport_places(a, places)) {
            player_state.position.x = places[b].position[0];
            player_state.position.y = places[b].position[1];
            player_state.position.z = places[b].position[2];
        }
        coop.restart_expected = 1;
        Quick_RestartOnMap(a);
    } else if (strcmp(what, "save") == 0) {
        int hosts = Coop_SaveIsTheHosts();

        if (!hosts) {
            Coop_GameSaved();
        }
        port_event("co-op save: the host's to write %d", hosts);
    } else if (strcmp(what, "quick") == 0) {
        port_quick_request_save(port_settings.quick_slot);
    } else if (strcmp(what, "xp") == 0) {
        player_state.experience += a;
    } else if (strcmp(what, "away") == 0) {
        port_coop_ask_send_away(a);
    } else if (strcmp(what, "goto") == 0) {
        port_coop_ask_visit(a);
    } else if (strcmp(what, "leave") == 0) {
        port_coop_ask_leave();
    }
    port_event("co-op script: %s %d %d", what, a, b);
}

static void run_script(void) {
    static const char *at;
    static int read;
    char what[16];
    unsigned vblank;
    int a = 0, b = 0;

    if (!read) {
        read = 1;
        at = getenv("KF4_COOP_SCRIPT");
    }
    if (at == NULL || sscanf(at, "%u %15s %d %d", &vblank, what, &a, &b) < 2 || coop.vblanks < vblank) {
        return;
    }
    what[strcspn(what, ";")] = 0;
    do_scripted(what, a, b);
    at = strchr(at, ';');
    at = at != NULL ? at + 1 : NULL;
}
#else
static void run_script(void) {}
#endif

/* ---- Each frame ---- */

static int due(u32 *at, u32 every) {
    if (coop.vblanks - *at < every) {
        return 0;
    }
    *at = coop.vblanks;
    return 1;
}

void Coop_AfterCreatures(void) {
    if (!in_room() || game_status.bit9) {
        port_coop_tell_view(&(PortCoopView){0});
        CoopBodies_HideAll();
        return;
    }
    stay_fallen();
    run_script();
    watch_player();
    take_hits();
    take_shots();
    note_motions();
    if (due(&coop.world_at, WORLD_VBLANKS)) {
        exchange_world();
    }
    if (due(&coop.pose_at, POSE_VBLANKS)) {
        tell_pose();
    }
    if (due(&coop.creatures_at, CREATURES_VBLANKS)) {
        tell_creatures();
    }
    if (due(&coop.character_at, CHARACTER_VBLANKS)) {
        keep_character();
    }
    show_others();
    tell_view();
    if (tracing() && due(&coop.trace_at, 60)) {
        trace();
    }
}

/* ---- The names ---- */

#define NAME_SIZE 0.8f
#define NAME_CHARS 16
#define NAME_FAR 6000.0f

/* The game's half-width glyphs are ASCII's: any other letter shows as a question mark here, and as it is in the menu */
static void ascii_name(const char *name, char *out) {
    int length = 0;

    for (; *name != 0 && length < NAME_CHARS; name++) {
        if (((u8)*name & 0xC0) != 0x80) {
            out[length++] = (u8)*name < 0x80 ? *name : '?';
        }
    }
    out[length] = 0;
}

static void draw_name(int n) {
    char full[64], name[NAME_CHARS + 1];
    f32 point[4], x, y;
    HudPacket p;
    int quadwords;

    if (!CoopBody_NamePoint(n, point) || CoopPlace_Distance(point, (const f32 *)&player_state.position) > NAME_FAR ||
        !port_coop_player_name(n, full, sizeof(full))) {
        return;
    }
    if (!arrow_path_on_screen(world_screen_matrix, point, &x, &y)) {
        return;
    }
    ascii_name(full, name);
    x -= HUD_SCREEN_X;
    y -= HUD_SCREEN_Y;
    quadwords = HUD_QUADWORDS_USE + HUD_QUADWORDS_TEXT((int)strlen(name)) + HUD_QUADWORDS_FIXED;
    if (x < 0 || x > HUD_WIDTH || y < 0 || y > HUD_HEIGHT || !HudPacket_Fits(quadwords)) {
        return;
    }
    HudPacket_QueueFont();
    HudPacket_Begin(&p, quadwords, (HudPlace){x, y, 1.0f});
    HudPacket_UseFont(&p);
    HudPacket_Text(&p, name, -hud_text_width(name, NAME_SIZE) / 2.0f, -20.0f, NAME_SIZE, hud_rgba(0x80, 0x7C, 0x70, 0x70));
    HudPacket_End(&p);
}

void Coop_DrawNames(void) {
    int n;

    if (!in_room() || map_draw_state.hud_shown == 0 || game_status.camera_mode != 0) {
        return;
    }
    for (n = 0; n < COOP_BODIES; n++) {
        draw_name(n);
    }
}
