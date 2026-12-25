/* verdot_film.c: PC-only. A mod's film (verdot_film.h). */
#include <math.h>

#include "common.h"
#include "core/game.h"
#include "map/map.h"
#include "player/player.h"
#include "port/cinematic_math.h"
#include "verdot_film.h"
#include "verdot_values.h"

#define PLACED_BY_SCRIPT 1 /* GameStatus.camera_mode */
#define LONGEST_SHOT_MS 600000
#define LEFT_S 60.0f /* a mod that forgot its film: this long after the last shot the player goes on */
#define PI 3.14159265358979323846
#define A_TURN 360000 /* thousandths of a degree */

extern GameStatus game_status;
extern CameraState camera_state;
extern MapDrawState map_draw_state;
extern MapSlot map_slots[2];
extern int current_map_slot;

static struct {
    int on;
    int map;
    int hud_was_shown;
    CinematicPose from, to;
    f32 at_s, length_s;
} film;

static int map_now(void) {
    return map_slots[current_map_slot & 1].tag;
}

static void place_camera(void) {
    CinematicPose now = cinematic_shot_at(&film.from, &film.to, film.at_s, film.length_s);
    int i;

    for (i = 0; i < 3; i++) {
        camera_state.position[i] = (f32)now.eye[i];
    }
    camera_state.pitch = (f32)now.pitch_rad;
    camera_state.yaw = (f32)now.yaw_rad;
    camera_state.roll = 0.0f;
}

static void end(void) {
    if (film.on) {
        film.on = 0;
        game_status.camera_mode = 0;
        game_status.player_control = 1;
        map_draw_state.hud_shown = film.hud_was_shown;
    }
}

int VerdotFilm_IsOn(void) {
    return film.on;
}

void VerdotFilm_Frame(f32 seconds) {
    if (!film.on) {
        return;
    }
    if (game_status.player_control != 0 || game_status.camera_mode != PLACED_BY_SCRIPT || map_now() != film.map ||
        film.at_s > film.length_s + LEFT_S) {
        end();
        return;
    }
    film.at_s += seconds;
    place_camera();
}

/* (place, heading, how far down it looks: thousandths of a degree, thousandths of a second) */
static const char *start_shot(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    f32 place[3];
    int i;

    if (!takes(args, count, "piii") || args[2].number < -A_TURN / 4 || args[2].number > A_TURN / 4 || args[3].number < 0 ||
        args[3].number > LONGEST_SHOT_MS) {
        return "film takes a place, a heading, how far down it looks and at most 600 seconds";
    }
    put_bool(result, 0);
    if (!film.on && game_status.player_control == 0) {
        return NULL; /* (a scene of the game's own) */
    }
    game_place(&args[0], place);
    for (i = 0; i < 3; i++) {
        if (!isfinite(place[i])) {
            return "that place is not in the world";
        }
        film.from.eye[i] = camera_state.position[i];
        film.to.eye[i] = place[i];
    }
    film.from.yaw_rad = camera_state.yaw;
    film.from.pitch_rad = camera_state.pitch;
    film.to.yaw_rad = -(double)(args[1].number % A_TURN) * PI / (A_TURN / 2);
    film.to.pitch_rad = -(double)args[2].number * PI / (A_TURN / 2);
    film.at_s = 0.0f;
    film.length_s = (f32)args[3].number / 1000.0f;
    if (!film.on) {
        film.hud_was_shown = map_draw_state.hud_shown;
    }
    film.map = map_now();
    film.on = 1;
    map_draw_state.hud_shown = 0;
    game_status.player_control = 0;
    game_status.camera_mode = PLACED_BY_SCRIPT;
    game_status.camera_look_mode = 0;
    game_status.camera_move_enabled = 0;
    place_camera();
    put_bool(result, 1);
    return NULL;
}

static const char *end_film(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    (void)count;
    (void)result;
    end();
    return NULL;
}

static const char *is_filming(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    (void)count;
    put_bool(result, film.on);
    return NULL;
}

const PortVerdotFunction verdot_film_functions[] = {
    {"film", start_shot},
    {"end_film", end_film},
    {"is_filming", is_filming},
    {NULL, NULL},
};
