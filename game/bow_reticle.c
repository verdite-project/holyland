/* bow_reticle.c: PC-only. The bow's reticle (game/bow_reticle.h).

   An arrow does not land at the middle of the screen: it leaves the bow's tip, beside the eye, flies faster the
   fuller the power gauge is and falls after a while. So the arrow loosed now is flown ahead here, as its effect will
   (kinds 80 to 82 in effect/fx_kinds.c), until it meets the map or an enemy, and the mark is drawn on that point. It is
   dim until letting go would loose the arrow. It shows
   only while the bow is drawn: before, the bow is down and its tip points elsewhere. Arrows that turn toward an enemy (kind 82) are flown straight, and doors and
   other map objects are not looked for.

   The tests against the map leave their result in the scratchpad, as the game's own do; it is put back after. */
#include "common.h"
#include "collision/collision.h"
#include "core/game.h"
#include "effect/effect.h"
#include "entity/entity.h"
#include "map/map.h"
#include "player/player.h"
#include "port/host.h"
#include "port/settings.h"
#include "arrow_path.h"
#include "bow_reticle.h"
#include "hud_packet.h"

extern PlayerState player_state;
extern PlayerItemDef weapon_defs[];
extern FxTableEntry fx_table[];
extern EffectDef effect_table[]; /* (effect/effect.c: a union of this and EffectTableEntry) */
extern MapDrawState map_draw_state;
extern GameStatus game_status;
extern u8 item_counts[];
extern char game_options[0x10];
extern f32 weapon_tip_position[4], weapon_tip_angles[4];
extern f32 world_screen_matrix[16];

void EffectAngle_ToVector(float length, Vector4 *out, Vector4 *angles);
void Collision_CastRayAtMap(f32 scale, void *position, void *direction);

/* ---- The bow -------------------------------------------------------------------------------------------------------- */
#define ACTION_SHOOTS 2       /* PlayerItemDef.action_handler_index of the bows */
#define STEP_DRAWING 1        /* PlayerState.item_action_step while the button is held (Player_DrawBow) */
#define KIND_BOW_DRAW 80      /* EffectDef.kind_index: the arrow on the string, */
#define KIND_ARROW 81         /* the arrow in flight, */
#define KIND_HOMING_ARROW 82  /* and the one that turns toward an enemy */
#define FULL_GAUGE 5000.0f

/* ---- The flight ------------------------------------------------------------------------------------------------------ */
#define TEST_FRAMES 4  /* the map is tested once for so many frames of flight */
#define MOST_TESTS 24  /* past these it is far off, where the mark hardly moves */

/* ---- The mark, in HUD pixels ----------------------------------------------------------------------------------------- */
#define HUD_SCREEN_X 1728.0f /* the HUD's 640 x 448 on the GS's screen (game/hud_packet.h) */
#define HUD_SCREEN_Y 1824.0f
#define DOT 1.0f             /* half the middle dot's side */
#define TICK_FROM 4.0f       /* the four ticks round it */
#define TICK_TO 8.0f
#define TICK_HALF 0.5f
#define EDGE 0.75f           /* dark, round each part, to show on a bright wall */
#define PARTS 5
#define MARK_QUADWORDS (2 * PARTS * HUD_QUADWORDS_RECT)
#define ALPHA_READY 0x80
#define ALPHA_DIM 0x30

/* The arrow that would be loosed now; 0 when what is held is no bow or it has no arrows */
static int arrow_now(ArrowPath *path) {
    const PlayerItemDef *bow = &weapon_defs[player_state.weapon];
    const EffectDef *draw, *arrow;
    Vector4 velocity;

    if (bow->action_handler_index != ACTION_SHOOTS || item_counts[bow->ammo_item_index] == 0 ||
        bow->second_magic_id >= 0x100) {
        return 0;
    }
    draw = &effect_table[fx_table[bow->second_magic_id].effect_id];
    if (draw->kind_index != KIND_BOW_DRAW || draw->radius_half >= EFFECT_DEF_COUNT) {
        return 0;
    }
    arrow = &effect_table[draw->radius_half];
    if (arrow->kind_index != KIND_ARROW && arrow->kind_index != KIND_HOMING_ARROW) {
        return 0;
    }
    EffectAngle_ToVector(draw->speed * ((float)player_state.power_gauge / FULL_GAUGE) + 1.0f, &velocity,
                         (Vector4 *)weapon_tip_angles);
    *path = (ArrowPath){
        .position = {weapon_tip_position[0], weapon_tip_position[1], weapon_tip_position[2]},
        .velocity = {velocity.x, velocity.y, velocity.z},
        .gravity = arrow->gravity,
        .straight_frames = arrow->radius_half,
    };
    return 1;
}

/* Where along from..to the nearest living enemy is met, up to `nearest` (1: none) */
static float meet_enemy(const float from[3], const float to[3], float nearest) {
    for (Entity *entity = active_entities_head; entity != NULL; entity = entity->next) {
        const Vector4 *base = &ENTITY_MODEL(entity)->position;
        float met;

        if ((entity->flags & (ENTITY_FLAG_LIVE | ENTITY_FLAG_DYING_MASK)) != ENTITY_FLAG_LIVE) {
            continue;
        }
        met = arrow_path_meets_cylinder(from, to, (const float[3]){base->x, base->y, base->z}, entity->radius,
                                        entity->height);
        if (met >= 0.0f && met < nearest) {
            nearest = met;
        }
    }
    return nearest;
}

/* Flies the arrow until it meets something; `landing` is where, or where it is after the last test */
static void fly_to_landing(ArrowPath *path, float landing[3]) {
    CollisionResult kept = *COLLISION_RESULT;

    for (int test = 0; test < MOST_TESTS; test++) {
        float from[4] = {path->position[0], path->position[1], path->position[2], 1.0f};
        float way[4] = {0};
        float met = 1.0f;

        arrow_path_fly(path, TEST_FRAMES);
        for (int i = 0; i < 3; i++) {
            way[i] = path->position[i] - from[i];
        }
        Collision_CastRayAtMap(1.0f, from, way);
        if (COLLISION_RESULT->hit != 0) {
            float dx = COLLISION_RESULT->point[0] - from[0], dy = COLLISION_RESULT->point[1] - from[1],
                  dz = COLLISION_RESULT->point[2] - from[2];
            float length = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);

            met = length > 0.0f ? sqrtf(dx * dx + dy * dy + dz * dz) / length : 0.0f;
        }
        met = meet_enemy(from, path->position, met);
        for (int i = 0; i < 3; i++) {
            landing[i] = from[i] + way[i] * met;
        }
        if (met < 1.0f) {
            break;
        }
    }
    *COLLISION_RESULT = kept;
}

static void draw_mark(float x, float y, int alpha) {
    static const HudBox parts[PARTS] = {
        {-DOT, -DOT, DOT, DOT},
        {-TICK_TO, -TICK_HALF, -TICK_FROM, TICK_HALF},
        {TICK_FROM, -TICK_HALF, TICK_TO, TICK_HALF},
        {-TICK_HALF, -TICK_TO, TICK_HALF, -TICK_FROM},
        {-TICK_HALF, TICK_FROM, TICK_HALF, TICK_TO},
    };
    float across = port_widescreen_squeeze(); /* the world's columns are wider than the HUD's */
    HudPacket p;

    if (!HudPacket_Fits(MARK_QUADWORDS + HUD_QUADWORDS_FIXED)) {
        return;
    }
    HudPacket_Begin(&p, MARK_QUADWORDS + HUD_QUADWORDS_FIXED, (HudPlace){x, y, 1.0f});
    for (int edge = 1; edge >= 0; edge--) {
        float out = edge ? EDGE : 0.0f;
        u64 colour = edge ? hud_rgba(0, 0, 0, alpha / 2) : hud_rgba(0x80, 0x78, 0x68, alpha);

        for (int i = 0; i < PARTS; i++) {
            HudBox b = parts[i];

            HudPacket_Rect(&p, (HudBox){(b.x0 - out) * across, b.y0 - out, (b.x1 + out) * across, b.y1 + out}, colour);
        }
    }
    HudPacket_End(&p);
}

void BowReticle_Draw(void) {
    ArrowPath path;
    float landing[3], x, y;

    if (!port_settings.bow_reticle || game_options[9] == 0 || map_draw_state.hud_shown == 0 ||
        game_status.camera_mode != 0 || player_state.death_timer != 0 ||
        player_state.item_action_step != STEP_DRAWING || !arrow_now(&path)) {
        return;
    }
    fly_to_landing(&path, landing);
    if (!arrow_path_on_screen(world_screen_matrix, landing, &x, &y)) {
        return;
    }
    x -= HUD_SCREEN_X;
    y -= HUD_SCREEN_Y;
    if (x < 0 || x > HUD_WIDTH || y < 0 || y > HUD_HEIGHT) {
        return;
    }
    draw_mark(x, y, player_state.draw_motion_complete != 0 ? ALPHA_READY : ALPHA_DIM);
}
