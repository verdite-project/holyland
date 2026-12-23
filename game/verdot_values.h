/* verdot_values.h: PC-only. What the functions scripts may ask (port/verdot.h) take and give, for the tables in game/verdot_*.c: a
   script's arguments looked at, and the results put. Any thread. */
#ifndef KF_VERDOT_VALUES_H
#define KF_VERDOT_VALUES_H

#include <string.h>

#include "common.h"
#include "port/content.h"
#include "port/verdot.h"

#define VERDOT_METRES 0.01f /* a game unit (Verdot's map_space.gd); the game's y and z point the other way */

static inline void put_int(PortVerdotValue *result, int64_t number) {
    result->type = PORT_VERDOT_INT;
    result->number = number;
}

static inline void put_float(PortVerdotValue *result, double real) {
    result->type = PORT_VERDOT_FLOAT;
    result->real = real;
}

static inline void put_bool(PortVerdotValue *result, int yes) {
    result->type = PORT_VERDOT_BOOL;
    result->number = yes != 0;
}

/* (text is good until the caller has read it: the function's own static buffer, or the game's) */
static inline void put_text(PortVerdotValue *result, const char *text) {
    result->type = PORT_VERDOT_TEXT;
    result->text = text;
}

static inline void put_place(PortVerdotValue *result, f32 x, f32 y, f32 z) {
    result->type = PORT_VERDOT_VECTOR3;
    result->vector[0] = x * VERDOT_METRES;
    result->vector[1] = -y * VERDOT_METRES;
    result->vector[2] = -z * VERDOT_METRES;
}

/* A script's place in the game's units */
static inline void game_place(const PortVerdotValue *place, f32 out[3]) {
    out[0] = place->vector[0] / VERDOT_METRES;
    out[1] = -place->vector[1] / VERDOT_METRES;
    out[2] = -place->vector[2] / VERDOT_METRES;
}

static inline int clamp_int(int64_t value, int low, int high) {
    return value < low ? low : value > high ? high : (int)value;
}

/* Whether the arguments are of these types, a letter each: i a whole number, b true or false, t a text, p a place */
static inline int takes(const PortVerdotValue *args, int count, const char *types) {
    int i;

    if (count != (int)strlen(types)) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        PortVerdotType wanted = types[i] == 'i'   ? PORT_VERDOT_INT
                                : types[i] == 'b' ? PORT_VERDOT_BOOL
                                : types[i] == 't' ? PORT_VERDOT_TEXT
                                                  : PORT_VERDOT_VECTOR3;

        if (args[i].type != wanted) {
            return 0;
        }
    }
    return 1;
}

/* An item named by a script ("my-mod/blood_gem", "23"): its number, -1 none */
static inline int named_item(const PortVerdotValue *name) {
    return name->type == PORT_VERDOT_TEXT ? port_content_item_number(name->text) : -1;
}

#endif
