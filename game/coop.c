/* (coop.h) */
#include "coop.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arrow_path.h"
#include "coop_body.h"
#include "coop_lying.h"
#include "coop_pose.h"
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
#include "port/coop.h"
#include "port/own_text.h"
#include "port/platform.h"
#include "port/quicksave.h"
#include "port/settings.h"
#include "port/teleport.h"
#include "quicksave.h"

#define PI 3.14159265f
#define ENTITY_TYPE_LAST_BOSS 99 /* (player/attack.c's) */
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

#define DOWN_FRAMES_LEAST (30 * 5)  /* a downed player lies this long, */
#define DOWN_FRAMES_MOST (30 * 30)  /* and no longer, when others are still up */
#define SAFE_DISTANCE 1500.0f       /* no enemy this near the player it returns beside: sooner than the most */
#define CREATURE_JUMP 600.0f        /* further than this from where it is shown: put there, not moved */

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

extern u8 map_script_flags[0x2000], story_flags[0x40], entity_group_state[0xC80], story_values[0x400];
extern u8 map_visited_flags[0x10], map_entry_flags[0x8000], map_entry_counters[0x80][0x40];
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

int Collision_FindFloorBelow(f32 reach, void *point_arg);
int Game_GetObjectActive(int map, int entry);
int Game_GetObjectState(int map, int entry);
int Game_GetObjectFlag(int map, int entry, int bit);
void Game_ResetProgress(void);
void Player_ResetForNewGame(void);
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
} Puppet;

static struct {
    int playing;              /* in the room's world */
    int restart_expected;     /* the session about to start is co-op's own */
    int arriving;             /* the host's world is loading */
    int returning_from_wipe;
    u8 *own_game;             /* a guest's, set aside */
    u8 *last_save;            /* the host's, which a party that is all down goes back to */
    u32 world;                /* the host's world's number */
    u32 vblanks, pose_at, creatures_at, world_at, character_at, trace_at, traced_objects, saved_at;
    u8 act, act_count;
    s32 last_magic, last_hp, hurt_frames;
    u8 last_step, last_bounced; /* PlayerState's item_action_step and weapon_bounced */
    int down_frames;
    Puppet puppets[2][SPAWNS];
} coop;

static int in_room(void) {
    return coop.playing && port_coop_stage() == PORT_COOP_STAGE_PLAYING;
}

/* ---- Places: a map's own coordinates and this machine's (the neighbouring map lies at map_load_state.position) ---- */

static int slot_of_map(int tag) {
    int slot;

    for (slot = 0; slot < 2; slot++) {
        if (map_slots[slot].loaded && map_slots[slot].tag == tag) {
            return slot;
        }
    }
    return -1;
}

static int map_on_disc(int tag) {
    int n;

    for (n = 0; n < port_teleport_map_count(); n++) {
        if (port_teleport_map(n) == tag) {
            return 1;
        }
    }
    return 0;
}

static void slot_origin(int slot, f32 origin[3]) {
    const f32 *neighbour = (const f32 *)&map_load_state.position;
    int i;

    for (i = 0; i < 3; i++) {
        origin[i] = slot == current_map_slot ? 0.0f : neighbour[i];
    }
}

static void to_map(int slot, const f32 world[3], f32 place[3]) {
    f32 origin[3];
    int i;

    slot_origin(slot, origin);
    for (i = 0; i < 3; i++) {
        place[i] = world[i] + origin[i];
    }
}

static void to_world(int slot, const f32 place[3], f32 world[3]) {
    f32 origin[3];
    int i;

    slot_origin(slot, origin);
    for (i = 0; i < 3; i++) {
        world[i] = place[i] - origin[i];
    }
}

static f32 distance_between(const f32 a[3], const f32 b[3]) {
    f32 x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

    return sqrtf(x * x + y * y + z * z);
}

/* ---- The shared world and a guest's character ---- */

static void share_world(void) {
    const PortCoopRegion regions[] = {
        {map_script_flags, sizeof(map_script_flags), PORT_COOP_STATE},
        {story_flags, sizeof(story_flags), PORT_COOP_STATE},
        {entity_group_state, sizeof(entity_group_state), PORT_COOP_STATE},
        {story_values, sizeof(story_values), PORT_COOP_STATE},
        {map_visited_flags, sizeof(map_visited_flags), PORT_COOP_STATE},
        {map_entry_flags, sizeof(map_entry_flags), PORT_COOP_STATE},
        {map_entry_counters, sizeof(map_entry_counters), PORT_COOP_STATE},
        {map_item_pickup_counts, sizeof(map_item_pickup_counts), PORT_COOP_STATE},
        {map_object_marks, sizeof(map_object_marks), PORT_COOP_STATE},
        {dropped_item_records, sizeof(dropped_item_records), PORT_COOP_DROPPED_ITEMS},
        {trigger_items, sizeof(trigger_items), PORT_COOP_TRIGGER_ITEMS},
        {item_counts, ITEM_COUNT, PORT_COOP_COUNTS},
        /* (255 in a shop's stock: as many as wanted) */
        {trade_stock_1, ITEM_COUNT, PORT_COOP_STATE},
        {trade_stock_2, ITEM_COUNT, PORT_COOP_STATE},
        {trade_stock_3, ITEM_COUNT, PORT_COOP_STATE},
        {trade_stock_4, ITEM_COUNT, PORT_COOP_STATE},
        {trade_stock_5, ITEM_COUNT, PORT_COOP_STATE},
        {&player_state.gold, sizeof(player_state.gold), PORT_COOP_PURSE},
    };

    port_coop_share(regions, (int)(sizeof(regions) / sizeof(regions[0])));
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

/* The character put on the new one the game just made; what it wore that the party's pack no longer has stays off */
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

static void keep_character(void) {
    static Character character;

    if (coop.own_game != NULL && in_room()) {
        read_character(&character);
        port_coop_character_write(coop.world, &character, sizeof(character));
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
    coop.playing = coop.arriving = coop.returning_from_wipe = coop.down_frames = 0;
    memset(coop.puppets, 0, sizeof(coop.puppets));
    CoopBodies_HideAll();
}

/* Out of the room; a guest's own game comes back */
static void go_home(const char *why) {
    u8 *own_game = coop.own_game;

    keep_character();
    port_coop_close(why);
    coop.own_game = NULL;
    forget_room();
    if (own_game != NULL) {
        restart_from(own_game);
        free(own_game);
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
        return; /* (asked again each frame, until the game is in play) */
    }
    if (port_coop_hosting()) {
        port_coop_open();
        if (port_coop_stage() != PORT_COOP_STAGE_NONE && keep_image(&coop.last_save)) {
            MapObject_SaveAllFlags();
            share_world();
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
    PortCoopPlace at;
    u8 kit[ITEM_COUNT];
    s32 kit_gold;
    int i, known;

    coop.world = port_coop_arrival(&at);
    if (!map_on_disc(at.map)) {
        go_home(OWN_WORD("The host is on a map this disc does not have."));
        return;
    }
    if (!coop.returning_from_wipe && !keep_image(&coop.own_game)) {
        go_home(OWN_WORD("There is not enough memory to join."));
        return;
    }
    if (coop.returning_from_wipe) {
        read_character(&character);
        character.hp_now = character.hp_base;
        known = character_valid(&character);
    } else {
        known = port_coop_character_read(coop.world, &character, sizeof(character)) && character_valid(&character);
    }
    Quick_NoLiveMaps(1); /* (the maps loaded now are the other world's: what is live in them is not to be filed) */
    Game_ResetProgress();
    Player_ResetForNewGame();
    Ini_Load(0x263);
    Game_NormalizeStartState();
    memcpy(kit, item_counts, sizeof(kit));
    kit_gold = player_state.gold;
    share_world();
    if (port_coop_stage() == PORT_COOP_STAGE_OVER) {
        Quick_NoLiveMaps(0);
        go_home(NULL);
        return;
    }
    if (known) {
        put_character(&character);
    } else { /* new to this world: its starting kit goes to the party */
        for (i = 1; i < ITEM_WEAPON_FIRST; i++) {
            item_counts[i] = item_counts[i] + kit[i] > 99 ? 99 : item_counts[i] + kit[i];
        }
        for (; i < ITEM_COUNT; i++) { /* (one of each weapon and each thing worn, as the game has it) */
            item_counts[i] = item_counts[i] | kit[i] ? 1 : 0;
        }
        player_state.gold += kit_gold;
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
    coop.down_frames = 0;
    restart_from(coop.last_save);
}

static void settle_after_restart(void) {
    if (coop.returning_from_wipe && coop.own_game == NULL) {
        share_world();
        port_coop_welcome_all();
    } else if (coop.arriving) {
        port_coop_arrived();
        coop.playing = 1;
    }
    coop.arriving = coop.returning_from_wipe = coop.down_frames = 0;
    memset(coop.puppets, 0, sizeof(coop.puppets));
}

void Coop_PollGame(void) {
    PortCoopRequest request = port_coop_request();

    if (game_status.bit9) {
        return; /* (leaving play already) */
    }
    if (request == PORT_COOP_LEAVE_ROOM || port_coop_stage() == PORT_COOP_STAGE_OVER) {
        if (Quick_WhyNotInPlay() == NULL || coop.own_game == NULL) {
            go_home(NULL);
        }
        return;
    }
    if (request == PORT_COOP_OPEN_ROOM) {
        open_room();
        return;
    }
    if (coop.arriving || (coop.returning_from_wipe && coop.own_game == NULL)) {
        settle_after_restart();
        return;
    }
    if (port_coop_take_wipe()) {
        coop.returning_from_wipe = 1;
    }
    if (port_coop_stage() == PORT_COOP_STAGE_ARRIVING && (Quick_WhyNotInPlay() == NULL || coop.returning_from_wipe)) {
        arrive();
        return;
    }
    if (in_room() && port_coop_take_save() && (coop.saved_at == 0 || coop.vblanks - coop.saved_at > GUEST_SAVES_APART)) {
        coop.saved_at = coop.vblanks;
        port_quick_request_save(port_settings.quick_slot);
    }
}

void Coop_Vblank(void) {
    coop.vblanks++;
    port_coop_poll(0);
}

void Coop_SessionStarts(void) {
    if (!coop.restart_expected && (coop.playing || port_coop_stage() != PORT_COOP_STAGE_NONE)) {
        port_coop_close(OWN_WORD("You left the co-op room: another game was started."));
        free(coop.own_game);
        coop.own_game = NULL;
        forget_room();
    }
    coop.restart_expected = 0;
}

const char *Coop_WhyNot(int loading) {
    if (port_coop_stage() == PORT_COOP_STAGE_NONE) {
        return NULL;
    }
    if (loading) {
        return OWN_WORD("leave the co-op room first");
    }
    return coop.own_game != NULL ? OWN_WORD("the host keeps this world's saves") : NULL;
}

int Coop_SaveIsTheHosts(void) {
    if (coop.own_game == NULL) {
        if (in_room()) {
            keep_image(&coop.last_save);
        }
        return 0;
    }
    port_coop_ask_save();
    keep_character();
    return 1;
}

/* ---- What this player does, told to the others ---- */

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

static void tell_pose(void) {
    PortCoopPose pose = {{0}};
    s32 most = player_state.hp_max > 0 ? player_state.hp_max : 1;
    s32 health = player_state.hp_now * 100 / most;

    pose.told_ms = (u32)((u64)coop.vblanks * 1001 / 60);
    pose.at.map = map_slots[current_map_slot].tag;
    to_map(current_map_slot, (const f32 *)&player_state.position, pose.at.place);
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
    port_coop_tell_pose(&pose);
    port_coop_stand(&pose.at);
}

static void show_others(void) {
    int n;

    for (n = 0; n < COOP_BODIES; n++) {
        PortCoopPose from;
        CoopBodyPose pose = {{0}};
        uint64_t peer;
        int slot;

        if (!port_coop_player(n, &from, &peer) || (slot = slot_of_map(from.at.map)) < 0) {
            CoopBody_Hide(n);
            continue;
        }
        to_world(slot, from.at.place, pose.position);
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

/* ---- The creatures ---- */

/* The people of the story, what cannot be hit and the last boss, whose fight counts on its own, are run by each machine */
static int shared_creature(const Entity *entity) {
    return entity->update_func != NULL && entity->spawn_index < SPAWNS && entity->group_id < 2 && entity->params->hit_points != 0 &&
           !(entity->flags & (ENTITY_FLAG_NOT_TARGETABLE | ENTITY_FLAG_40000)) &&
           entity->spawn_info->type_id != ENTITY_TYPE_LAST_BOSS;
}

static Puppet *puppet_of(const Entity *entity) {
    return &coop.puppets[(int)entity->group_id][entity->spawn_index];
}

static u16 whole_distance(const Entity *entity) {
    f32 distance = distance_between(entity->model->position, (const f32 *)&player_state.position);

    return (u16)(distance < 65000.0f ? distance : 65000.0f);
}

static int live(const Entity *entity) {
    return (entity->flags & ENTITY_FLAG_LIVE) && !(entity->flags & ENTITY_FLAG_DYING_MASK) && entity->hit_points != 0;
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

    to_world(entity->group_id, now->place, place);
    for (i = 0; i < 3; i++) {
        at[i] = distance_between(place, at) > CREATURE_JUMP ? place[i] : at[i] + (place[i] - at[i]) * 0.35f;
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
    to_world(entity->group_id, now.place, entity->model->position);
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
        entity->hit_points = 0;
        ENTITY_FLAG_HIT_BITS(entity)->hit_source = 1;
        return 0;
    }
    if (!puppet->shown) {
        puppet->shown = 1;
        puppet->step_mode = ENTITY_FLAG_BITS(entity)->bits11;
    }
    puppet->fell_elsewhere = 0;
    entity->hit_points = now.hit_points < entity->params->hit_points ? now.hit_points : entity->params->hit_points;
    place_puppet(entity, &now);
    animate_puppet(entity, puppet, &now);
    return 1;
}

int Coop_HitCreature(Entity *entity, int damage) {
    if (!in_room() || !shared_creature(entity) || !puppet_of(entity)->shown) {
        return 0;
    }
    port_coop_tell_hit(map_slots[(int)entity->group_id].tag, entity->spawn_index, (u8)entity->spawn_info->type_id, damage);
    return 1;
}

int Coop_LeavesDrops(const Entity *entity) {
    return !in_room() || !shared_creature(entity) || !puppet_of(entity)->fell_elsewhere;
}

static Entity *creature_at(int map, int spawn, int type) {
    int slot = slot_of_map(map);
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
        entity->hit_points = damage < entity->hit_points ? entity->hit_points - damage : 0;
        entity->last_hit_damage = (u16)damage;
        entity->flags |= ENTITY_FLAG_HIT_BY_PLAYER;
        ENTITY_FLAG_HIT_BITS(entity)->hit_strength = damage * 3 < entity->params->hit_points ? 1 : 2;
        ENTITY_FLAG_HIT_BITS(entity)->hit_source = 1;
        entity->knockback_heading = wrapped(entity->model->rotation[1] + PI);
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
            to->motion = (u8)entity->animation_index;
            to->motion_count = puppet->motion_count;
            to->hit_points = entity->hit_points;
            to->distance = whole_distance(entity);
            to_map(slot, entity->model->position, to->place);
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

/* This machine's changes go out before the others' come in: then what differs from the live maps is theirs */
static void exchange_world(void) {
    MapObject_SaveAllFlags();
    port_coop_tell_world();
    if (port_coop_poll(1)) {
        refresh_maps();
    }
}

int Coop_PlayerNear(const f32 point[3], f32 reach) {
    int n;

    for (n = 0; in_room() && n < PORT_COOP_OTHERS; n++) {
        PortCoopPose pose;
        uint64_t peer;
        f32 at[3];
        int slot;

        if (port_coop_player(n, &pose, &peer) && (slot = slot_of_map(pose.at.map)) >= 0) {
            to_world(slot, pose.at.place, at);
            if (distance_between(at, point) < reach) {
                return 1;
            }
        }
    }
    return 0;
}

/* ---- Down and up again ---- */

static int enemy_near(const f32 point[3]) {
    const Entity *entity;

    for (entity = active_entities_head; entity != NULL; entity = entity->next) {
        if (shared_creature(entity) && live(entity) && distance_between(entity->model->position, point) < SAFE_DISTANCE) {
            return 1;
        }
    }
    return 0;
}

/* Someone still up; 0: everyone is down */
static int find_standing(PortCoopPose *pose) {
    uint64_t peer;
    int n;

    for (n = 0; n < PORT_COOP_OTHERS; n++) {
        if (port_coop_player(n, pose, &peer) && pose->act != COOP_ACT_DOWN) {
            return 1;
        }
    }
    return 0;
}

static void stand_up(void) {
    player_state.death_timer = 0;
    player_state.hp_now = player_state.hp_max > 1 ? player_state.hp_max / 2 : 1;
    player_state.rotation.x = 0.0f;
    player_state.ground_kills = 0;
    player_state.fall_speed = 0.0f;
    player_state.airborne_start_y = player_state.position.y;
    coop.down_frames = 0;
}

/* Beside a player on a map that is loaded, or by loading the map it is on */
static void return_beside(const PortCoopPose *other) {
    int slot = slot_of_map(other->at.map);
    f32 at[4];

    if (slot == current_map_slot) {
        to_world(slot, other->at.place, at);
        at[3] = 1.0f;
        at[1] -= 50.0f;
        if (Collision_FindFloorBelow(1000.0f, at)) {
            player_state.position.x = at[0];
            player_state.position.z = at[2];
            player_state.position.y = at[1] + 50.0f;
        }
        stand_up();
        return;
    }
    if (!map_on_disc(other->at.map)) {
        stand_up();
        return;
    }
    stand_up();
    player_state.position.x = other->at.place[0];
    player_state.position.y = other->at.place[1];
    player_state.position.z = other->at.place[2];
    coop.restart_expected = 1;
    Quick_RestartOnMap(other->at.map);
}

int Coop_StaysDown(void) {
    PortCoopPose other;

    if (!in_room()) {
        return coop.playing && coop.own_game != NULL; /* (a guest whose room is ending: its own game comes back) */
    }
    if (port_coop_player_count() == 0 && coop.own_game == NULL) {
        return 0; /* a host by itself: the game's own way */
    }
    coop.down_frames++;
    if (!find_standing(&other)) {
        if (coop.own_game == NULL && coop.down_frames > DOWN_FRAMES_LEAST) {
            go_back();
        }
        return 1;
    }
    if (coop.down_frames > DOWN_FRAMES_MOST ||
        (coop.down_frames > DOWN_FRAMES_LEAST && slot_of_map(other.at.map) == current_map_slot && !enemy_near(other.at.place))) {
        return_beside(&other);
    }
    return 1;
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
    port_event("co-op trace: map %02d hp %d xp %d gold %d pack %08x scripts %08x story %08x groups %08x objects %08x items %08x",
               map_slots[current_map_slot].tag, player_state.hp_now, player_state.experience, player_state.gold,
               sum_of(item_counts, ITEM_COUNT), sum_of(map_script_flags, sizeof(map_script_flags)),
               sum_of(story_flags, sizeof(story_flags)), sum_of(entity_group_state, sizeof(entity_group_state)),
               sum_of(map_entry_flags, sizeof(map_entry_flags)), sum_of(dropped_item_records, sizeof(dropped_item_records)));
    trace_scripts();
    for (entity = active_entities_head; entity != NULL && length < (int)sizeof(line) - 60; entity = entity->next) {
        if (shared_creature(entity)) {
            length += snprintf(line + length, sizeof(line) - length, " %d:%s hp%d (%.0f %.0f)", entity->spawn_index,
                               puppet_of(entity)->shown ? "theirs" : live(entity) ? "ours" : "gone", entity->hit_points,
                               entity->model->position[0], entity->model->position[2]);
        }
    }
    if (length != 0) {
        port_event("co-op creatures:%s", line);
    }
}

#ifndef KF4_PLAYER_BUILD
/* ---- KF4_COOP_SCRIPT="VBLANK WHAT A B;...": what a test does at a vblank, which a player would take minutes to ----
   hit SPAWN DAMAGE: as Attack_HitEntity; gold N; item ITEM N; wear WEAPON (and arrows for it); look N: hundredths of a radian up; kill 0: this player falls; object N ON: as its lever; kind K ON: every one of a kind;
   drop ITEM, pile GOLD: before the player; garble N: N bytes of the shared world;
   map N: this player there; save: as at a save point; leave */

static void do_scripted(const char *what, int a, int b) {
    if (strcmp(what, "hit") == 0) {
        Entity *entity;

        for (entity = active_entities_head; entity != NULL; entity = entity->next) {
            if (entity->group_id == current_map_slot && entity->spawn_index == a && live(entity) && !Coop_HitCreature(entity, b)) {
                entity->hit_points = b < entity->hit_points ? entity->hit_points - b : 0;
                ENTITY_FLAG_HIT_BITS(entity)->hit_source = 1;
            }
        }
    } else if (strcmp(what, "gold") == 0) {
        player_state.gold += a;
    } else if (strcmp(what, "item") == 0 && a > 0 && a < ITEM_COUNT) {
        item_counts[a] = (u8)(item_counts[a] + b);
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
    } else if (strcmp(what, "map") == 0 && map_on_disc(a)) {
        coop.restart_expected = 1;
        Quick_RestartOnMap(a);
    } else if (strcmp(what, "save") == 0) {
        port_event("co-op save: the host's to write %d", Coop_SaveIsTheHosts());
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
    static int tracing = -1;

    if (tracing < 0) {
        tracing = getenv("KF4_COOP_TRACE") != NULL;
    }
    if (!in_room() || game_status.bit9) {
        CoopBodies_HideAll();
        return;
    }
    run_script();
    watch_player();
    take_hits();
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
    if (tracing && due(&coop.trace_at, 60)) {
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

    if (!CoopBody_NamePoint(n, point) || distance_between(point, (const f32 *)&player_state.position) > NAME_FAR ||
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
