/* verdot_object.c: PC-only (game/verdot_object.h). A place, a turn and a size are the model's, which the game builds its picture and its
   collision from each frame. Nothing of them is in a save; whether an object is there and open is, as the game keeps it. */
#include <math.h>
#include <stddef.h>

#include "common.h"
#include "core/game.h"
#include "map/map.h"
#include "port/mods.h"
#include "verdot_object.h"
#include "verdot_values.h"

#define MAP_SLOTS 2
#define MAP_OBJECTS 0x200
#define KIND_MOTIONS 8 /* MapObjectUnk04.anims */
#define DEGREE 0.017453292f
#define FULL_LIGHT 128.0f
#define LEAST_SIZE 0.01f
#define MOST_SIZE 100.0f

extern MapObject map_slot_objects[MAP_SLOTS][MAP_OBJECTS];
extern s32 map_object_counts[MAP_SLOTS];
extern MapSlot map_slots[MAP_SLOTS];
extern int current_map_slot;
MapRecordInfo *Map_FindRecordAtInSlot(CameraState *place, f32 above, int slot);
void MapObject_Activate(MapObject *object);
void MapObject_Break(MapObject *object);
void MapObject_Deactivate(MapObject *object);
void MapObject_PlayScriptedAnim(MapObject *object, int anim, int stays);
void MapObject_SetScripted(MapObject *object, int scripted);
void MapObject_SetScriptedBit21(MapObject *object, int runs);
void MapObject_Signal(MapObject *object, int signal);

int64_t VerdotObject_Number(const MapObject *object) {
    ptrdiff_t at = object - &map_slot_objects[0][0];
    int slot = (int)(at / MAP_OBJECTS);

    if (at < 0 || at >= MAP_SLOTS * MAP_OBJECTS || !map_slots[slot].loaded) {
        return -1;
    }
    return (int64_t)map_slots[slot].tag * PORT_MODS_OBJECT_ROWS + at % MAP_OBJECTS;
}

/* The object of a number when its map is loaded, NULL when not */
static MapObject *object_of(int64_t number) {
    int slot;

    if (number < 0 || number >= port_mods_object_limit()) {
        return NULL;
    }
    for (slot = 0; slot < MAP_SLOTS; slot++) {
        int row = (int)(number % PORT_MODS_OBJECT_ROWS);

        if (map_slots[slot].loaded && map_slots[slot].tag == number / PORT_MODS_OBJECT_ROWS && row < map_object_counts[slot]) {
            return &map_slot_objects[slot][row];
        }
    }
    return NULL;
}

static const char *object_here(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    if (!takes(args, count, "i")) {
        return "object_here takes an object";
    }
    put_bool(result, object_of(args[0].number) != NULL);
    return NULL;
}

/* The object of a number in args[0], or NULL with the problem */
static MapObject *object_asked(const PortVerdotValue *args, int count, const char *types, const char **problem) {
    MapObject *object;

    if (!takes(args, count, types)) {
        *problem = "an object's function takes the object, and what to do with it";
        return NULL;
    }
    object = object_of(args[0].number);
    *problem = object == NULL ? "the object's map is not loaded (HolylandObject.here says so)" : NULL;
    return object;
}

static const char *object_position(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const MapObject *object = object_asked(args, count, "i", &problem);

    if (object != NULL) {
        put_place(result, object->model->position.x, object->model->position.y, object->model->position.z);
    }
    return problem;
}

static const char *object_signal(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "ii", &problem);

    (void)result;
    if (object != NULL) {
        MapObject_Signal(object, clamp_int(args[1].number, 0, 1));
    }
    return problem;
}

/* How many objects the map the player is in has, those hidden or used up too */
static const char *object_count(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, map_slots[current_map_slot & 1].loaded ? map_object_counts[current_map_slot & 1] : 0);
    return count == 0 ? NULL : "object_count takes nothing";
}

/* MapObjectDefinition.kind: (object) */
static const char *object_kind(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const MapObject *object = object_asked(args, count, "i", &problem);

    if (object != NULL) {
        put_int(result, object->definition->kind);
    }
    return problem;
}

/* Whether a door, chest or lid is open: (object) */
static const char *object_open(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "i", &problem);

    if (object != NULL) {
        put_bool(result, MAP_OBJECT_BITS(object)->bit17);
    }
    return problem;
}

/* ---- Moved about ------------------------------------------------------------------------------------------------- */
static int is_finite(const PortVerdotValue *place) {
    return isfinite(place->vector[0]) && isfinite(place->vector[1]) && isfinite(place->vector[2]);
}

/* Who stands on it goes with it, as on the game's own lifts (Player_Move): so says its kind, until the map is loaded again */
static void carry(MapObject *object) {
    MAP_OBJECT_DEF_FLAGS(object->definition) |= MAP_OBJECT_DEF_CARRIES;
}

/* (object, place): it is there at once, and is lit and seen as what stands in that piece of the map */
static const char *object_move_to(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "ip", &problem);
    MapRecordInfo *piece;
    f32 place[3];

    (void)result;
    if (object == NULL) {
        return problem;
    }
    if (!is_finite(&args[1])) {
        return "that is no place";
    }
    game_place(&args[1], place);
    object->model->position.x = place[0];
    object->model->position.y = place[1];
    object->model->position.z = place[2];
    piece = Map_FindRecordAtInSlot((CameraState *)&object->model->position, 0.0f, MAP_OBJECT_BYTES(object)->map_slot & 1);
    if (piece != NULL) { /* (over nothing: it stays with the piece it was in) */
        object->map_record = (sptr)piece;
    }
    carry(object);
    return NULL;
}

/* In degrees, as Godot has them: the game turns z, x, then y, with y and z the other way (Verdot's map_space.gd) */
static const char *object_rotation(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const MapObject *object = object_asked(args, count, "i", &problem);

    if (object != NULL) {
        result->type = PORT_VERDOT_VECTOR3;
        result->vector[0] = object->model->rotation.x / DEGREE;
        result->vector[1] = -object->model->rotation.y / DEGREE;
        result->vector[2] = -object->model->rotation.z / DEGREE;
    }
    return problem;
}

static f32 half_turn_at_most(f32 degrees) {
    return remainderf(degrees, 360.0f) * DEGREE;
}

static const char *object_turn_to(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "ip", &problem);

    (void)result;
    if (object == NULL) {
        return problem;
    }
    if (!is_finite(&args[1])) {
        return "that is no rotation";
    }
    object->model->rotation.x = half_turn_at_most(args[1].vector[0]);
    object->model->rotation.y = half_turn_at_most(-args[1].vector[1]);
    object->model->rotation.z = half_turn_at_most(-args[1].vector[2]);
    carry(object);
    return NULL;
}

static const char *object_scale(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const MapObject *object = object_asked(args, count, "i", &problem);

    if (object != NULL) {
        result->type = PORT_VERDOT_VECTOR3;
        result->vector[0] = object->model->scale_x;
        result->vector[1] = object->model->scale_y;
        result->vector[2] = object->model->scale_z;
    }
    return problem;
}

/* What is reached around it grows and shrinks with it (MapObject_InitMap): the farther of its two sides on the ground */
static void set_reach(MapObject *object, f32 was, f32 now) {
    const f32 margin = 100.0f;

    if (object->reach_radius > 0.0f) {
        object->reach_radius = (object->reach_radius - margin) * now / was + margin;
        object->model->radius = object->reach_radius;
    }
    object->interact_radius = (object->interact_radius - margin) * now / was + margin;
}

static const char *object_set_scale(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "ip", &problem);
    f32 was;
    int i;

    (void)result;
    if (object == NULL) {
        return problem;
    }
    for (i = 0; i < 3; i++) {
        if (!(fabsf(args[1].vector[i]) >= LEAST_SIZE && fabsf(args[1].vector[i]) <= MOST_SIZE)) { /* (below 0: mirrored, as some of the disc's) */
            return "an object's scale is from 0.01 to 100, or as far below 0";
        }
    }
    was = fmaxf(fabsf(object->model->scale_x), fabsf(object->model->scale_z));
    if (was > 0.0f) {
        set_reach(object, was, fmaxf(fabsf(args[1].vector[0]), fabsf(args[1].vector[2])));
    }
    object->model->scale_x = args[1].vector[0];
    object->model->scale_y = args[1].vector[1];
    object->model->scale_z = args[1].vector[2];
    return NULL;
}

/* ---- There or not, and what it does ------------------------------------------------------------------------------ */
static const char *object_shown(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const MapObject *object = object_asked(args, count, "i", &problem);

    if (object != NULL) {
        put_bool(result, object->state_flags & MAP_OBJECT_IN_USE);
    }
    return problem;
}

/* (object, whether): one that is not is neither seen nor in the way. The game remembers it. */
static const char *object_show(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "ib", &problem);

    (void)result;
    if (object == NULL) {
        return problem;
    }
    if (args[1].number != 0) {
        MapObject_Activate(object);
    } else {
        MapObject_Deactivate(object);
    }
    return NULL;
}

static int has_motions(const MapObject *object) {
    return (object->model->model_flags & 1) != 0;
}

/* (object, which of its kind's motions, whether it goes on for ever): false when it has none of that number. The script has it from then on:
   its kind's own doings stand still until object_let_go. */
static const char *object_play(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "iib", &problem);
    int motion;

    if (object == NULL) {
        return problem;
    }
    put_bool(result, 0);
    if (!has_motions(object) || args[1].number < 0 || args[1].number >= KIND_MOTIONS) {
        return NULL;
    }
    motion = object->definition->anims[args[1].number].anim;
    if (motion < 0 || motion >= MODEL_CHANNEL(object->model)->limit) {
        return NULL;
    }
    MapObject_SetScripted(object, 1);
    MapObject_PlayScriptedAnim(object, (int)args[1].number, args[2].number != 0);
    MapObject_SetScriptedBit21(object, 1);
    put_bool(result, 1);
    return NULL;
}

/* Whether a motion of object_play's still runs; one that goes on for ever always does */
static const char *object_playing(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    const MapObject *object = object_asked(args, count, "i", &problem);

    if (object != NULL) {
        put_bool(result, (object->state_flags & MAP_OBJECT_SCRIPTED) && has_motions(object) &&
                             ((object->state_flags & MAP_OBJECT_FLAG_400000) || MODEL_CHANNEL(object->model)->frame != 0));
    }
    return problem;
}

static const char *object_let_go(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "i", &problem);

    (void)result;
    if (object != NULL) {
        MapObject_SetScripted(object, 0);
    }
    return problem;
}

/* As by a blow, with its kind's splinters and sound: false when its kind does not break */
static const char *object_break(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "i", &problem);

    if (object == NULL) {
        return problem;
    }
    put_bool(result, (object->state_flags & MAP_OBJECT_IN_USE) && object->definition->bit11);
    if (result->number != 0) {
        MapObject_Break(object);
    }
    return NULL;
}

/* (object, its red, green and blue as parts of what they are; how much of it is seen, in percent) */
static const char *object_tint(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *problem;
    MapObject *object = object_asked(args, count, "ipi", &problem);

    (void)result;
    if (object == NULL) {
        return problem;
    }
    if (!is_finite(&args[1])) {
        return "that is no colour";
    }
    object->model->colour_red = fmaxf(args[1].vector[0], 0.0f) * FULL_LIGHT;
    object->model->colour_green = fmaxf(args[1].vector[1], 0.0f) * FULL_LIGHT;
    object->model->colour_blue = fmaxf(args[1].vector[2], 0.0f) * FULL_LIGHT;
    object->model->alpha = (f32)clamp_int(args[2].number, 0, 100) * FULL_LIGHT / 100.0f;
    return NULL;
}

const PortVerdotFunction verdot_object_functions[] = {
    {"object_here", object_here},
    {"object_position", object_position},
    {"object_signal", object_signal},
    {"object_open", object_open},
    {"object_count", object_count},
    {"object_kind", object_kind},
    {"object_move_to", object_move_to},
    {"object_rotation", object_rotation},
    {"object_turn_to", object_turn_to},
    {"object_scale", object_scale},
    {"object_set_scale", object_set_scale},
    {"object_shown", object_shown},
    {"object_show", object_show},
    {"object_play", object_play},
    {"object_playing", object_playing},
    {"object_let_go", object_let_go},
    {"object_break", object_break},
    {"object_tint", object_tint},
    {NULL, NULL},
};
