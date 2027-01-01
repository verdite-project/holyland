/* easy_reach.c: PC-only. Easier Interaction (game/easy_reach.h).

   The game picks an item up only when it is within 30 degrees of the middle of the view, and not beyond the point of
   the floor looked at; so one on the floor is never found with a level view. Here it is enough to stand where the game
   lets it be picked up (within 300, at the same height) with it in front. A pedestal is found by the game only when the
   middle of the view is right on it; here, when it is in front and as near as the game asks.

   The game's tests leave their result in the scratchpad; it is put back after. */
#include <math.h>

#include "common.h"
#include "collision/collision.h"
#include "core/game.h"
#include "entity/entity.h"
#include "map/map.h"
#include "map_object/map_object.h"
#include "player/player.h"
#include "port/host.h"
#include "easy_reach.h"
#include "reach_rules.h"

#define KIND_PEDESTAL 13
#define KIND_MARKER 19
#define OBJECT_SHOWN 0x4           /* MapObject.state_flags: as Interact_FindTarget asks */
#define ITEM_MIDDLE 30.0f          /* an item is looked for this far over the floor it lies on, */
#define ITEM_DEPTH 10.0f           /* and what is met this near to it is not in the way */
#define TAKER_DEPTH 60.0f          /* the same of a pedestal, some of them set in a wall; */
#define PLACE_DEPTH 200.0f         /* and of one known only by its place, in the foot of what it stands for */
#define FRONT_SIDE_RAD 1.30899694f /* 75 degrees: a thing with a front is used from there, not from behind */

extern GameStatus game_status;
extern PlayerState player_state;
extern EventRunner view_ray_status;
extern CameraState camera_state;
extern MapSlot map_slots[2];
extern MapObject map_slot_objects[][0x200];
extern int current_map_slot;
extern ItemCommonDef item_common_defs[];

void Collision_CastRayAtMapLists(f32 scale, void *position, void *direction, s32 lists);
void Collision_HitRayObj(MapObject *object, f32 *origin, f32 *direction, f32 reach);

/* the item to pick up, and how far it is, while Interact_FindTarget searches */
static ItemNode *offered_item;
static float offered_distance;

static float length_of(const float way[3]) {
    return sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
}

/* Whether a map object stands in the way of a ray: a door, or one with a collision mesh, as the game's search sees it */
static int can_hide(const MapObject *object) {
    int kind = object->definition->kind;

    return (object->state_flags & MAP_OBJECT_IN_USE) && (object->state_flags & OBJECT_SHOWN) &&
           (object->source->collision_mesh_index != 0xFFFF || kind == 1 || kind == 2 || kind == 6 || kind == 0x11);
}

/* Whether nothing is between the eyes and a point `way` from them, but for the last `depth` and `target` itself */
static int in_sight(const float way[3], float depth, const MapObject *target) {
    CollisionResult kept = *COLLISION_RESULT;
    float length = length_of(way), reach = length - depth;
    float direction[4] = {0};
    int clear;

    if (reach <= 0.0f) {
        return 1;
    }
    for (int i = 0; i < 3; i++) {
        direction[i] = way[i] / length;
    }
    Collision_CastRayAtMapLists(reach, &camera_state, direction, 7); /* walls and floors */
    clear = COLLISION_RESULT->hit == 0 || COLLISION_RESULT->distance >= reach;
    for (int map = 0; map < 2 && clear; map++) {
        for (int i = 0; map_slots[map].loaded != 0 && i < map_object_counts[map] && clear; i++) {
            MapObject *object = &map_slot_objects[map][i];

            if (object == target || !can_hide(object)) {
                continue;
            }
            Collision_HitRayObj(object, (f32 *)&camera_state, direction, reach);
            clear = COLLISION_RESULT->hit == 0;
        }
    }
    *COLLISION_RESULT = kept;
    return clear;
}

/* ---- Picking an item up --------------------------------------------------------------------------------------------- */
int EasyReach_Begin(void) {
    offered_item = NULL;
    return port_easy_reach() && game_status.bit1 && !PLAYER_STATUS(&player_state)->bit35;
}

void EasyReach_OfferItem(ItemNode *node) {
    const Vector4 *at = &node->model->position;
    float way[3] = {at->x - camera_state.position[0], at->y - ITEM_MIDDLE - camera_state.position[1],
                    at->z - camera_state.position[2]};
    float distance = length_of(way);

    if ((offered_item != NULL && offered_distance <= distance) || !reach_item_in_front(way, view_ray_status.view_direction) ||
        !in_sight(way, ITEM_DEPTH, (const MapObject *)node->map_object)) {
        return;
    }
    offered_item = node;
    offered_distance = distance;
}

ItemNode *EasyReach_TakeItem(void) {
    const MapObject *faced = (const MapObject *)view_ray_status.current;

    if (view_ray_status.facing_item != NULL || view_ray_status.facing_entity != NULL) {
        return NULL;
    }
    if (faced != NULL && (faced->definition->kind != 0 || faced->source->use_script != 0)) {
        return NULL; /* (plain scenery, kind 0 with no script, does nothing when used) */
    }
    return offered_item;
}

/* ---- Using an item on something ------------------------------------------------------------------------------------- */
/* The items that do nothing but by what takes them (Player_UseItem says "Nothing happened") */
static int needs_taker(int item) {
    int type = item_common_defs[item].type;

    return type == 1 || type == 4 || type == 5 || type == 8;
}

/* Whether it takes items: a marker, a pedestal that waits for one */
static int is_stand(const MapObject *object) {
    int kind = object->definition->kind;

    return kind == KIND_MARKER || (kind == KIND_PEDESTAL && object->source->kind_param_0 != 0);
}

/* The way from the eyes to it: to the middle of its collision mesh, or to its place when it has none */
static void way_to(const MapObject *object, float way[3]) {
    const CollisionMesh *mesh = (const CollisionMesh *)object->model->strips;
    const f32 *m = (const f32 *)object->model->collision_matrix;
    float at[3] = {object->model->position.x, object->model->position.y, object->model->position.z};

    if (object->source->collision_mesh_index != 0xFFFF && mesh != NULL && mesh->point_count > 0) {
        const Vector4 *points = EE_PTR(const Vector4 *, mesh->points);
        float low[3] = {INFINITY, INFINITY, INFINITY}, high[3] = {-INFINITY, -INFINITY, -INFINITY};

        for (u32 k = 0; k < (u32)mesh->point_count; k++) {
            for (int i = 0; i < 3; i++) {
                float p = m[i] * points[k].x + m[4 + i] * points[k].y + m[8 + i] * points[k].z + m[12 + i];

                low[i] = fminf(low[i], p);
                high[i] = fmaxf(high[i], p);
            }
        }
        for (int i = 0; i < 3; i++) {
            at[i] = (low[i] + high[i]) / 2;
        }
    }
    for (int i = 0; i < 3; i++) {
        way[i] = at[i] - camera_state.position[i];
    }
}

static int from_its_front(MapObject *object) {
    float limit = object->definition->facing_angle;

    return limit == 0.0f || fabsf(MapObject_GetTurnToward(object, &player_state.position)) <= fmaxf(limit, FRONT_SIDE_RAD);
}

void EasyReach_FaceTaker(int item) {
    const Entity *person = (const Entity *)view_ray_status.facing_entity;
    const MapObject *faced = (const MapObject *)view_ray_status.current;
    const uint32_t *script = (const uint32_t *)map_slots[current_map_slot].script;
    MapObject *best = NULL;
    float best_centredness = -1.0f;

    if (!port_easy_reach() || !needs_taker(item) || (person != NULL && person->spawn_info->item_script_id != 0) ||
        (faced != NULL && (is_stand(faced) || faced->source->item_use_script != 0))) {
        return;
    }
    for (int i = 0; i < map_object_counts[current_map_slot]; i++) {
        MapObject *object = &map_slot_objects[current_map_slot][i];
        float way[3], centredness;

        if (!(object->state_flags & MAP_OBJECT_IN_USE) || !(object->state_flags & OBJECT_SHOWN) ||
            (!is_stand(object) && (object->source->item_use_script == 0 ||
                                   !reach_script_asks_for(script, object->source->item_use_script, item)))) {
            continue;
        }
        way_to(object, way);
        centredness = reach_centredness(way, view_ray_status.view_direction);
        if (centredness <= best_centredness || length_of(way) >= object->interact_radius + 100.0f ||
            !reach_thing_in_front(way, view_ray_status.view_direction) || !from_its_front(object) ||
            !in_sight(way, object->source->collision_mesh_index != 0xFFFF ? TAKER_DEPTH : PLACE_DEPTH, object)) {
            continue;
        }
        best = object;
        best_centredness = centredness;
    }
    if (best != NULL) {
        view_ray_status.current = best;
    }
}
