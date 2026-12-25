/* verdot_world.c: PC-only. The world as mods' scripts ask of it (verdot_world.h). */
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "core/game.h"
#include "effect/effect.h"
#include "gfx/screen.h"
#include "map/map.h"
#include "player/player.h"
#include "port/content.h"
#include "port/disc_members.h"
#include "port/mods.h"
#include "port/own_text.h"
#include "port/teleport.h"
#include "script/script.h"
#include "sound/sound.h"
#include "sound/sound_game.h"
#include "verdot_values.h"
#include "verdot_world.h"

#define FULL_VOLUME 64          /* sfx_volume's scale (Sound_PlayMapVolume) */
#define SOUND_REACH 2500.0f     /* how far the game's own sounds at a place are heard (Sound_PlayMapAt) */
#define STORY_FLAGS 0x40
#define STORY_VALUES 0x400
#define MAP_FLAGS 0x40          /* of each map in map_script_flags */
#define MAPS_WITH_FLAGS (0x2000 / MAP_FLAGS)
#define TRADE_TABLES 5          /* ui/trade.c's trade_stock_tables */
#define NO_HEADING (-1000.0f)
#define NO_MAGIC 0xFFFF /* EffectActor.effect_param of an effect no magic is behind */
#define MUSIC_OPTION 1 /* the options' volumes, 0 to 127 */
#define SOUNDS_OPTION 2

extern PlayerState player_state;
void EffectAngle_FromVector(void *angles, void *direction); /* effect/fx_shared.c */
extern GameStatus game_status;
extern MapSlot map_slots[2];
extern int current_map_slot;
extern u8 game_options[0x10];
extern ScreenFade screen_fade;
extern SoundLoadQueue sound_load_queue;
extern u8 story_flags[STORY_FLAGS];
extern u8 story_values[STORY_VALUES];
extern u8 map_script_flags[0x2000];
void MapChange_StartToMap(int map);
void MapChange_StartToPosition(int map, Vector4 *position);

static struct {
    int map;
    f32 heading; /* the game's, in radians; NO_HEADING: no warp under way */
} warping = {-1, NO_HEADING};

/* ---- Other maps -------------------------------------------------------------------------------------------------- */
static int map_exists(int64_t map) {
    int i;

    if (map < 0 || map > 999) {
        return 0;
    }
    if (port_mods_map_mod((int)map) != NULL) {
        return 1;
    }
    for (i = 0; i < port_teleport_map_count(); i++) {
        if (port_teleport_map(i) == map) {
            return 1;
        }
    }
    return 0;
}

static void warp_to(int map, f32 x, f32 y, f32 z, f32 heading) {
    Vector4 place = {x, y, z, 1.0f};

    warping.map = map;
    warping.heading = heading;
    MapChange_StartToPosition(map, &place);
}

/* (map, place, heading: thousandths of a degree, 0 to -Z and rising to the left as Godot's) */
static const char *warp(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    f32 place[3];

    if (!takes(args, count, "ipi")) {
        return "warp takes a map, a place and a heading";
    }
    put_bool(result, 0);
    if (!map_exists(args[0].number)) {
        return "there is no such map";
    }
    if (screen_fade.step == 0) {
        game_place(&args[1], place);
        warp_to((int)args[0].number, place[0], place[1], place[2], -(f32)(args[2].number % 360000) * 0.017453292f / 1000.0f);
        put_bool(result, 1);
    }
    return NULL;
}

/* (map) where the game has the player come into it */
static const char *enter(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    PortTeleportPlace start[PORT_TELEPORT_PLACES];

    if (!takes(args, count, "i")) {
        return "enter takes a map";
    }
    put_bool(result, 0);
    if (!map_exists(args[0].number)) {
        return "there is no such map";
    }
    if (screen_fade.step != 0) {
        return NULL;
    }
    if (map_slots[current_map_slot & 1].tag != args[0].number) {
        MapChange_StartToMap((int)args[0].number);
    } else if (port_teleport_places((int)args[0].number, start) > 0) {
        warp_to((int)args[0].number, start[0].position[0], start[0].position[1], start[0].position[2], start[0].heading);
    }
    put_bool(result, 1);
    return NULL;
}

static const char *map_title(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *title;

    if (!takes(args, count, "i")) {
        return "map_title takes a map";
    }
    title = map_exists(args[0].number) ? port_mods_map_title((int)args[0].number) : "";
    put_text(result, title != NULL ? title : port_own_text(port_teleport_map_name((int)args[0].number)));
    return NULL;
}

void VerdotWorld_Frame(void) {
    const MapSlot *slot = &map_slots[current_map_slot & 1];

    port_verdot_set_volumes(game_options[SOUNDS_OPTION], game_options[MUSIC_OPTION]);
    if (warping.heading != NO_HEADING && slot->loaded && slot->tag == warping.map) {
        player_state.rotation.y = warping.heading;
        warping.heading = NO_HEADING;
    }
}

/* ---- Sounds ------------------------------------------------------------------------------------------------------ */
/* ("common", "map" or "menu": the bank; its number there; volume: percent) */
static const char *play_sound(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int sound, volume;

    (void)result;
    if (!takes(args, count, "tii") || args[1].number < 0 || args[1].number > 0x7F) {
        return "a sound is a bank, a number from 0 to 127 and a volume";
    }
    sound = (int)args[1].number;
    volume = clamp_int(args[2].number, 0, 100);
    if (strcmp(args[0].text, "map") == 0) {
        Sound_PlayMapVolume((u8)sound, volume * FULL_VOLUME / 100);
    } else if (strcmp(args[0].text, "common") == 0) {
        Sound_PlayCommon(sound);
    } else if (strcmp(args[0].text, "menu") == 0) {
        Sound_PlayMenu(sound);
    } else {
        return "a sound's bank is \"common\", \"map\" or \"menu\"";
    }
    return NULL;
}

/* (bank, number, place) heard from there, as the game's own sounds at a place */
static const char *play_sound_at(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    f32 place[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    (void)result;
    if (!takes(args, count, "tip") || args[1].number < 0 || args[1].number > 0x7F) {
        return "a sound at a place is a bank, a number from 0 to 127 and the place";
    }
    game_place(&args[2], place);
    if (strcmp(args[0].text, "map") == 0) {
        Sound_PlayMapAtRange((u8)args[1].number, 0, place, SOUND_REACH);
    } else if (strcmp(args[0].text, "common") == 0) {
        Sound_PlayCommonAt(SOUND_REACH, (int)args[1].number, place);
    } else {
        return "the bank of a sound at a place is \"common\" or \"map\"";
    }
    return NULL;
}

/* (effect, place, direction) shown there, flying that way; false: no room for more. Nobody's, so it hurts nobody */
static const char *show_effect(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    Vector4 place = {0.0f, 0.0f, 0.0f, 1.0f}, toward = {0.0f, 0.0f, 0.0f, 0.0f}, angles = {0.0f, 0.0f, 0.0f, 0.0f};
    int effect = takes(args, count, "tpp") ? port_content_effect_number(args[0].text) : -1;

    if (effect < 0) {
        return "show_effect takes an effect there is, a place and a direction";
    }
    game_place(&args[1], &place.x);
    game_place(&args[2], &toward.x);
    if (toward.x != 0.0f || toward.y != 0.0f || toward.z != 0.0f) {
        EffectAngle_FromVector(&angles, &toward);
    }
    put_bool(result, Effect_Spawn(effect, &place, &angles, NULL, NO_MAGIC, NULL) >= 0);
    return NULL;
}

/* (number) the music of the maps with that number, until the player goes to another map; false: the disc has none */
static const char *play_music(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    char name[32];

    if (!takes(args, count, "i")) {
        return "play_music takes a number";
    }
    snprintf(name, sizeof(name), "snd/bgm%03d.sq", clamp_int(args[0].number, 0, 999));
    put_bool(result, port_disc_has_member(name));
    if (port_disc_has_member(name) && sound_load_queue.bgm_id != args[0].number) {
        sound_load_queue.bgm_id = (int)args[0].number;
        sound_load_queue.bgm_load_pending = 1;
    }
    return NULL;
}

/* ---- The story: bytes the maps' scripts read and write, all in the save -------------------------------------------- */
/* The byte of (which, number), or (which, map, number) for "map"; NULL with the problem */
static u8 *story_byte(const PortVerdotValue *args, int count, const char **problem) {
    *problem = NULL;
    if (count == 2 && takes(args, count, "ti") && strcmp(args[0].text, "flag") == 0 && args[1].number >= 0 && args[1].number < STORY_FLAGS) {
        return &story_flags[args[1].number];
    }
    if (count == 2 && takes(args, count, "ti") && strcmp(args[0].text, "value") == 0 && args[1].number >= 0 &&
        args[1].number < STORY_VALUES) {
        return &story_values[args[1].number];
    }
    if (count == 3 && takes(args, count, "tii") && strcmp(args[0].text, "map") == 0 && args[1].number >= 0 &&
        args[1].number < MAPS_WITH_FLAGS && args[2].number >= 0 && args[2].number < MAP_FLAGS) {
        return &map_script_flags[args[1].number * MAP_FLAGS + args[2].number];
    }
    *problem = "the story has flags 0 to 63, values 0 to 1023, and flags 0 to 63 of each map";
    return NULL;
}

static const char *story(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const u8 *byte = story_byte(args, count, &problem);

    if (byte != NULL) {
        put_int(result, *byte);
    }
    return problem;
}

/* (as story's, then the number put there: 0 to 255) */
static const char *set_story(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    u8 *byte;

    (void)result;
    if (count < 1 || args[count - 1].type != PORT_VERDOT_INT) {
        return "set_story takes the number to put last";
    }
    byte = story_byte(args, count - 1, &problem);
    if (byte != NULL) {
        *byte = (u8)clamp_int(args[count - 1].number, 0, 255);
    }
    return problem;
}

/* (script) starts a script of the map's; false: it runs already, or no more can run now */
static const char *run_script(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int script;

    if (!takes(args, count, "i") || args[0].number < 1 || args[0].number > 0xFFFF) {
        return "run_script takes a script's number";
    }
    script = (int)args[0].number;
    if (!Script_IsInMap(script)) {
        return "the map has no script with that number";
    }
    put_bool(result, !Script_IsRunning(script));
    if (!Script_IsRunning(script)) {
        Script_Start(script, 0); /* (its answer is a place that may be 0) */
        put_bool(result, Script_IsRunning(script));
    }
    return NULL;
}

static const char *script_running(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    if (!takes(args, count, "i")) {
        return "script_running takes a script's number";
    }
    put_bool(result, Script_IsRunning((int)args[0].number) != 0);
    return NULL;
}

/* ("trade" and its screen, "smith" or "save" and 0) the main loop opens it at the end of the frame (GameLoop_OpenRequestedMenu) */
static const char *open_screen(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes(args, count, "ti")) {
        return "open_screen takes a screen and a number";
    }
    if (strcmp(args[0].text, "trade") == 0) {
        if (args[1].number < 0 || args[1].number >= TRADE_TABLES) {
            return "the game's traders are 0 to 4";
        }
        game_status.trade_screen_id = (int)args[1].number;
        game_status.bit3 = TRUE;
    } else if (strcmp(args[0].text, "smith") == 0) {
        game_status.bit4 = TRUE;
    } else if (strcmp(args[0].text, "save") == 0) {
        game_status.save_requested = TRUE;
    } else {
        return "a screen is \"trade\", \"smith\" or \"save\"";
    }
    return NULL;
}

/* ("ending": the game's end and its movie, or "title") The main loop leaves the play at the end of the frame, as at the game's own end
   (ScriptCmd_ExitMainLoop) */
static const char *leave_game(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    GameStatusSplitBits *status = GAME_STATUS_SPLIT_BITS(&game_status);

    (void)result;
    if (!takes(args, count, "t") || (strcmp(args[0].text, "ending") != 0 && strcmp(args[0].text, "title") != 0)) {
        return "leave_game takes \"ending\" or \"title\"";
    }
    status->bit9 = TRUE;
    status->bit10 = strcmp(args[0].text, "ending") == 0;
    status->bit11 = 0;
    return NULL;
}

const PortVerdotFunction verdot_world_functions[] = {
    {"leave_game", leave_game},
    {"warp", warp},
    {"enter", enter},
    {"map_title", map_title},
    {"show_effect", show_effect},
    {"play_sound", play_sound},
    {"play_sound_at", play_sound_at},
    {"play_music", play_music},
    {"story", story},
    {"set_story", set_story},
    {"run_script", run_script},
    {"script_running", script_running},
    {"open_screen", open_screen},
    {NULL, NULL},
};
