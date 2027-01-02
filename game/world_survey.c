/* world_survey.c: PC-only, developers' builds. See world_survey.h. */
#include "world_survey.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "collision/collision.h"
#include "core/game.h"
#include "entity/entity.h"
#include "item/item.h"
#include "map/map.h"
#include "map_object/map_object.h"
#include "math/vu0.h"
#include "model/model.h"
#include "player/player.h"

int Player_CollideWithMap(void);
void Player_CollideWithMapObjects(int climb);
void Collision_PushOutOfBoxObj(MapObject *, f32 *, f32, f32);
void Collision_PushOutOfDoubleDoorObj(MapObject *, f32 *, f32, f32);
void Collision_PushOutOfQuadObj(void *, f32 *, f32, f32);
void Collision_PushOutOfMeshObj(MapObject *, f32 *, f32, f32);
void Collision_CastRayAtMapLists(f32, void *, void *, s32);
void Collision_HitRayObj(MapObject *, f32 *, f32 *, f32);

extern PlayerState player_state;
extern PlayerState player_previous;
extern int current_map_slot;
extern MapSlot map_slots[2];
extern MapObject map_slot_objects[][0x200];
extern s32 map_object_counts[2];
extern f32 player_gravity[6];
extern f32 D_00446954[];

#define BODY_RADIUS 100.0f
#define BODY_HEIGHT 230.0f
#define EYE_HEIGHT 220.0f
#define STEP 100.0f          /* one step of the walk */
#define CELL 70.0f           /* one node for each; smaller than a step slantwise, or a step could end where it began */
#define CELL_HEIGHT 60.0f
#define SUBSTEPS 4
#define MOST_NODES 400000
#define MOST_INSIDE 3        /* objects a node may be inside of at once */
#define MOST_FALL 12000.0f
#define REACH 300.0f
#define SETTLE_VBLANKS 240   /* after the map's start: its script has set it up */

typedef struct {
    f32 position[3];
    s16 inside[MOST_INSIDE]; /* -1: none */
    s16 record;
    u8 origin, water, effect, kills;
    int next; /* in its hash chain */
} Node;

typedef struct {
    f32 position[3];
    f32 speed; /* how fast it landed */
    int stands; /* 0: it fell out of the map */
    s16 record;
    u8 water, effect, kills;
} Landing;

static Node *nodes;
static int node_count;
static int *chains;
static FILE *out;
static int surveying_slot;
#define CHAINS 65536

static MapObject *object_at(int index) {
    return &map_slot_objects[surveying_slot][index];
}

static int object_count(void) {
    return map_object_counts[surveying_slot];
}

static int is_door(const MapObject *object) {
    int kind = object->definition->kind;

    return kind == 1 || kind == 2 || kind == 6 || kind == 0x11;
}

/* ---- One step of the player ---- */

static void put_player(const f32 position[3]) {
    player_state.position.x = position[0];
    player_state.position.y = position[1];
    player_state.position.z = position[2];
    player_state.fall_speed = 0.0f;
    player_state.step_per_frame = player_state.step_remainder = 0.0f;
    player_state.status_bits &= ~((1L << 33) | (1L << 34) | (1L << 36) | (1L << 38) | (1L << 39));
    player_state.floor_map_object = NULL;
    player_state.touched_map_object = NULL;
    player_state.stepped_on_entity = NULL;
    player_state.death_timer = 0;
    player_previous = player_state;
}

/* A frame as Player_Update and Player_Move run it, without the pad and the creatures */
static void frame(f32 dx, f32 dz) {
    int row;

    player_previous = player_state;
    player_state.ground_effect_kind = 6;
    player_state.ground_kills = 0;
    player_state.ground_effect_active = 0;
    player_state.status_bits &= ~((1L << 38) | (1L << 39));
    player_state.status_bits |= 1L << 34;
    player_state.water_surface_y = D_00446954[0];
    row = (player_previous.status_bits >> 39) & 1 ? 3 : (player_previous.status_bits >> 38) & 1 ? 2 : 0;
    player_state.fall_speed += player_gravity[row];
    player_state.position.x += dx;
    player_state.position.z += dz;
    Player_CollideWithMap();
    Player_CollideWithMapObjects(1);
    current_map_slot = surveying_slot;
}

static int airborne(void) {
    return ((player_state.status_bits >> 33) & 1) || ((player_state.status_bits >> 34) & 1);
}

static Landing step_from(const f32 from[3], f32 dx, f32 dz) {
    Landing landing;
    int i;

    memset(&landing, 0, sizeof(landing));
    put_player(from);
    for (i = 0; i < SUBSTEPS; i++) {
        frame(dx / SUBSTEPS, dz / SUBSTEPS);
        landing.speed = player_previous.fall_speed;
    }
    for (i = 0; i < 4000 && airborne(); i++) {
        landing.speed = player_state.fall_speed;
        if (player_state.position.y - from[1] > MOST_FALL) {
            return landing;
        }
        frame(0.0f, 0.0f);
    }
    landing.stands = !airborne();
    landing.position[0] = player_state.position.x;
    landing.position[1] = player_state.position.y;
    landing.position[2] = player_state.position.z;
    landing.record = player_state.map_index == 0xFFFF ? -1 : (s16)player_state.map_index;
    landing.water = (player_state.status_bits >> 38) & 1 ? (player_state.status_bits >> 39) & 1 ? 2 : 1 : 0;
    landing.effect = player_state.ground_effect_active ? (u8)player_state.ground_effect_kind : 255;
    landing.kills = player_state.ground_kills != 0;
    return landing;
}

/* ---- Objects in the way ---- */

static int pushes(MapObject *object, const f32 position[3]) {
    f32 at[4] = {position[0], position[1], position[2], 1.0f};
    f32 dx = object->model->position.x - at[0], dz = object->model->position.z - at[2];
    f32 reach = object->reach_radius + BODY_RADIUS;

    if (object->reach_radius <= 0.0f || dx * dx + dz * dz > reach * reach) {
        return 0;
    }
    at[1] -= 20.0f; /* (a thing stepped onto is not in the way) */
    switch (object->definition->kind) {
    case 1:
        Collision_PushOutOfBoxObj(object, at, BODY_HEIGHT, BODY_RADIUS);
        break;
    case 2:
        Collision_PushOutOfDoubleDoorObj(object, at, BODY_HEIGHT, BODY_RADIUS);
        break;
    case 17:
        Collision_PushOutOfQuadObj(object, at, BODY_HEIGHT, BODY_RADIUS);
        break;
    case 18:
        return 0;
    default:
        if (object->model->strips == NULL) {
            return 0;
        }
        Collision_PushOutOfMeshObj(object, at, BODY_HEIGHT, BODY_RADIUS);
        break;
    }
    return fabsf(at[0] - position[0]) > 2.0f || fabsf(at[2] - position[2]) > 2.0f;
}

/* The objects that push a player standing there, at most MOST_INSIDE */
static void find_inside(const f32 position[3], s16 inside[MOST_INSIDE]) {
    int i, found = 0;

    for (i = 0; i < MOST_INSIDE; i++) {
        inside[i] = -1;
    }
    for (i = 0; i < object_count() && found < MOST_INSIDE; i++) {
        if (pushes(object_at(i), position)) {
            inside[found++] = (s16)i;
        }
    }
}

static f32 kept_reach[MOST_INSIDE];

static void open_objects(const s16 inside[MOST_INSIDE]) {
    int i;

    for (i = 0; i < MOST_INSIDE && inside[i] >= 0; i++) {
        kept_reach[i] = object_at(inside[i])->reach_radius;
        object_at(inside[i])->reach_radius = 0.0f;
    }
}

static void close_objects(const s16 inside[MOST_INSIDE]) {
    int i;

    for (i = 0; i < MOST_INSIDE && inside[i] >= 0; i++) {
        object_at(inside[i])->reach_radius = kept_reach[i];
    }
}

/* The ones of `of` that still push at the position, kept in their order */
static void keep_pushing(const f32 position[3], const s16 of[MOST_INSIDE], s16 kept[MOST_INSIDE]) {
    int i, count = 0;

    for (i = 0; i < MOST_INSIDE; i++) {
        kept[i] = -1;
    }
    for (i = 0; i < MOST_INSIDE && of[i] >= 0; i++) {
        if (pushes(object_at(of[i]), position)) {
            kept[count++] = of[i];
        }
    }
}

/* ---- The nodes ---- */

static int cell_of(f32 value, f32 size) {
    return (int)floorf(value / size);
}

static u32 chain_of(const f32 position[3]) {
    u32 x = (u32)cell_of(position[0], CELL), y = (u32)cell_of(position[1], CELL_HEIGHT), z = (u32)cell_of(position[2], CELL);

    return (x * 73856093u ^ y * 19349663u ^ z * 83492791u) % CHAINS;
}

static int same_node(const Node *node, const f32 position[3], const s16 inside[MOST_INSIDE]) {
    return cell_of(node->position[0], CELL) == cell_of(position[0], CELL) &&
           cell_of(node->position[1], CELL_HEIGHT) == cell_of(position[1], CELL_HEIGHT) &&
           cell_of(node->position[2], CELL) == cell_of(position[2], CELL) &&
           memcmp(node->inside, inside, sizeof(node->inside)) == 0;
}

/* The node where the landing is, made when new; -1 when there are too many */
static int node_for(const Landing *landing, const s16 inside[MOST_INSIDE]) {
    u32 chain = chain_of(landing->position);
    const MapRecordInfo *record;
    Node *node;
    int i;

    for (i = chains[chain]; i >= 0; i = nodes[i].next) {
        if (same_node(&nodes[i], landing->position, inside)) {
            return i;
        }
    }
    if (node_count >= MOST_NODES) {
        return -1;
    }
    node = &nodes[node_count];
    memcpy(node->position, landing->position, sizeof(node->position));
    memcpy(node->inside, inside, sizeof(node->inside));
    record = landing->record >= 0 ? (const MapRecordInfo *)map_slots[surveying_slot].records + landing->record : NULL;
    node->record = landing->record;
    node->origin = record != NULL ? record->neighbour_origin_index : 255;
    node->water = landing->water;
    node->effect = landing->effect;
    node->kills = landing->kills;
    node->next = chains[chain];
    chains[chain] = node_count;
    fprintf(out, "N %d %.0f %.0f %.0f %d %d %d %d %d", node_count, node->position[0], node->position[1], node->position[2], node->record,
            node->origin, node->water, node->effect, node->kills);
    for (i = 0; i < MOST_INSIDE && inside[i] >= 0; i++) {
        fprintf(out, " %d", inside[i]);
    }
    fprintf(out, "\n");
    return node_count++;
}

static void step_node(int from, f32 dx, f32 dz) {
    s16 own[MOST_INSIDE], opened[MOST_INSIDE], kept[MOST_INSIDE], in_the_way[MOST_INSIDE];
    f32 start[3], ahead[3];
    Landing landing;
    int i, j, count, to;

    memcpy(own, nodes[from].inside, sizeof(own));
    memcpy(start, nodes[from].position, sizeof(start));
    open_objects(own);
    landing = step_from(start, dx, dz);
    close_objects(own);
    if (!landing.stands) {
        fprintf(out, "V %d\n", from);
    } else {
        keep_pushing(landing.position, own, kept);
        to = node_for(&landing, kept);
        if (to >= 0 && to != from) {
            fprintf(out, "E %d %d %.0f\n", from, to, landing.speed);
        }
    }
    ahead[0] = start[0] + dx;
    ahead[1] = start[1];
    ahead[2] = start[2] + dz;
    find_inside(ahead, in_the_way);
    memcpy(opened, own, sizeof(opened));
    for (count = 0; count < MOST_INSIDE && opened[count] >= 0; count++) {
    }
    for (i = 0, j = count; i < MOST_INSIDE && in_the_way[i] >= 0 && count < MOST_INSIDE; i++) {
        int k, known = 0;

        for (k = 0; k < count; k++) {
            known |= opened[k] == in_the_way[i];
        }
        if (!known) {
            opened[count++] = in_the_way[i];
        }
    }
    if (count == j) {
        return;
    }
    open_objects(opened);
    landing = step_from(start, dx, dz);
    close_objects(opened);
    if (landing.stands) {
        keep_pushing(landing.position, opened, kept);
        if (kept[0] >= 0 && (to = node_for(&landing, kept)) >= 0 && to != from) {
            fprintf(out, "E %d %d %.0f\n", from, to, landing.speed);
        }
    }
}

static int seed(f32 x, f32 y, f32 z) {
    f32 at[3] = {x, y, z};
    s16 inside[MOST_INSIDE], kept[MOST_INSIDE];
    Landing landing;

    find_inside(at, inside);
    open_objects(inside);
    landing = step_from(at, 0.0f, 0.0f);
    close_objects(inside);
    if (!landing.stands || landing.position[1] - y > 1500.0f) {
        return -1;
    }
    keep_pushing(landing.position, inside, kept);
    return node_for(&landing, kept);
}

/* ---- What is in reach ---- */

static int sees(const Node *node, const f32 target[3], int target_object) {
    f32 eye[4] = {node->position[0], node->position[1] - EYE_HEIGHT, node->position[2], 1.0f};
    f32 way[4] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2], 0.0f};
    f32 distance = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    int i;

    if (distance < 1.0f) {
        return 1;
    }
    for (i = 0; i < 3; i++) {
        way[i] /= distance;
    }
    Collision_CastRayAtMapLists(2000.0f, eye, way, 7);
    if (COLLISION_RESULT->hit != 0 && COLLISION_RESULT->distance < distance - 60.0f) {
        return 0;
    }
    for (i = 0; i < object_count(); i++) {
        MapObject *object = object_at(i);

        if (i == target_object || object->reach_radius <= 0.0f || !is_door(object)) {
            continue;
        }
        if (fabsf(object->model->position.x - eye[0]) > 1000.0f || fabsf(object->model->position.z - eye[2]) > 1000.0f) {
            continue;
        }
        Collision_HitRayObj(object, eye, way, distance);
        if (COLLISION_RESULT->hit != 0) {
            f32 *hit = (f32 *)COLLISION_RESULT;
            f32 dx = hit[0] - eye[0], dy = hit[1] - eye[1], dz = hit[2] - eye[2];

            if (sqrtf(dx * dx + dy * dy + dz * dz) < distance - 30.0f) {
                return 0;
            }
        }
    }
    return 1;
}

static void find_reach(char kind, int index, const f32 target[3], f32 reach, int target_object) {
    int i;

    for (i = 0; i < node_count; i++) {
        const Node *node = &nodes[i];
        f32 dx = target[0] - node->position[0], dy = target[1] - node->position[1], dz = target[2] - node->position[2];

        if (node->inside[0] >= 0 || dx * dx + dz * dz > reach * reach || dy < -REACH - 120.0f || dy > 120.0f) {
            continue;
        }
        if (sees(node, target, target_object)) {
            fprintf(out, "T %c %d %d\n", kind, index, i);
        }
    }
}

static void find_ladder_ends(int index, MapObject *object) {
    int end, i;

    object->model->update_bone_points(object->model);
    for (end = 0; end < 2; end++) {
        const f32 *point = (const f32 *)object->model->get_point(object->model, end);
        int put = seed(point[0], point[1] - 20.0f, point[2]);

        if (put >= 0) {
            fprintf(out, "P %d %d %d\n", index, end, put);
        }
        for (i = 0; i < node_count; i++) {
            const f32 *at = nodes[i].position;
            f32 reach = ((MapObjectUnk08Array *)object->source)->words[end * 3] + 50.0f;
            f32 dx = point[0] - at[0], dz = point[2] - at[2];

            if (nodes[i].inside[0] < 0 && dx * dx + dz * dz < reach * reach && fabsf(point[1] - at[1]) < 100.0f) {
                fprintf(out, "L %d %d %d\n", index, end, i);
            }
        }
    }
}

/* ---- The survey ---- */

static void survey(void) {
    const MapSlot *slot = &map_slots[surveying_slot];
    const MapSlotUnk08 *header = (const MapSlotUnk08 *)slot->header;
    const EntitySpawnInfo *spawns;
    const MapItemDef *items;
    int i, turn;

    fprintf(out, "M %d %d %d\n", slot->tag, object_count(), header->record_count);
    spawns = (const EntitySpawnInfo *)((const char *)slot->origins + 0x200 + header->object_count * sizeof(MapObjectUnk08));
    items = (const MapItemDef *)(spawns + header->spawn_count);
    seed(header->player_start_x, header->player_start_y - 10.0f, header->player_start_z);
    for (i = 0; i < header->item_count; i++) {
        seed(items[i].position.x, items[i].position.y - 20.0f, items[i].position.z);
    }
    for (i = 0; i < header->spawn_count; i++) {
        seed(spawns[i].spawn_x, spawns[i].spawn_y - 20.0f, spawns[i].spawn_z);
    }
    for (i = 0; i < object_count(); i++) {
        const Vector4 *at = &object_at(i)->model->position;

        for (turn = 0; turn < 8; turn++) {
            f32 angle = turn * 0.785398163f;

            seed(at->x + sinf(angle) * 250.0f, at->y - 40.0f, at->z + cosf(angle) * 250.0f);
        }
    }
    for (i = 0; i < object_count(); i++) {
        if (object_at(i)->definition->kind == 0xF) {
            find_ladder_ends(i, object_at(i));
        }
    }
    for (i = 0; i < node_count; i++) {
        for (turn = 0; turn < 8; turn++) {
            f32 angle = turn * 0.785398163f;

            step_node(i, sinf(angle) * STEP, cosf(angle) * STEP);
        }
    }
    for (i = 0; i < object_count(); i++) {
        if (object_at(i)->definition->kind == 0xF) {
            find_ladder_ends(i, object_at(i));
        }
    }
    for (i = 0; i < header->item_count; i++) {
        find_reach('I', i, &items[i].position.x, REACH, -1);
    }
    for (i = 0; i < header->spawn_count; i++) {
        f32 at[3] = {spawns[i].spawn_x, spawns[i].spawn_y - 50.0f, spawns[i].spawn_z};

        find_reach('S', i, at, REACH, -1);
    }
    for (i = 0; i < object_count(); i++) {
        MapObject *object = object_at(i);
        int kind = object->definition->kind;
        f32 at[3] = {object->model->position.x, object->model->position.y - 50.0f, object->model->position.z};

        if (kind == 5 || kind == 9) {
            continue; /* (lights and fading things are not used) */
        }
        find_reach('O', i, at, object->interact_radius > 250.0f ? object->interact_radius : 250.0f, i);
    }
}

void WorldSurvey_Vblank(void) {
    static int vblanks;
    const char *path = getenv("KF4_WORLD_SURVEY");
    const char *map = getenv("KF4_WORLD_SURVEY_MAP");
    int i;

    if (path == NULL || map == NULL || map_slots[current_map_slot].loaded == 0 || map_slots[current_map_slot].tag != atoi(map)) {
        vblanks = 0;
        return;
    }
    if (++vblanks < SETTLE_VBLANKS) {
        return;
    }
    out = fopen(path, "w");
    nodes = malloc(MOST_NODES * sizeof(Node));
    chains = malloc(CHAINS * sizeof(int));
    if (out == NULL || nodes == NULL || chains == NULL) {
        fprintf(stderr, "world survey: cannot write %s\n", path);
        exit(1);
    }
    for (i = 0; i < CHAINS; i++) {
        chains[i] = -1;
    }
    surveying_slot = current_map_slot;
    map_slots[current_map_slot == 0].loaded = 0;
    map_object_counts[current_map_slot == 0] = 0;
    survey();
    if (fclose(out) != 0) {
        fprintf(stderr, "world survey: %s is not whole\n", path);
        exit(1);
    }
    fprintf(stderr, "world survey: map %s, %d places stood on\n", map, node_count);
    _Exit(0);
}
