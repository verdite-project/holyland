/* coop_body.c: PC-only. (game/coop_body.h) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "coop_body.h"
#include "coop_figure.h"
#include "entity/entity.h"
#include "item/item.h"
#include "map/map.h"
#include "model/model.h"
#include "player/player.h"
#include "port/platform.h"

#define MODEL_BYTES 0x140000 /* the disc's largest pieces together make 0xF0000 */
#define PIECE_BYTES_MOST 0x100000u
#define SECTOR_BYTES 2048u
#define FLASH_FRAMES 3
#define GAME_FRAMES_A_SECOND 30.0f
/* The menu's figure is 172 units tall, its eyes at about 160; the player's own eyes are 220 above the feet
   (GameLoop_UpdateCamera). 1.4 is also what the game draws many of its own people at (model_scale_percent). */
#define FIGURE_SCALE 1.4f
#define NAME_HEIGHT 275.0f   /* world units above where it stands (up is -y); the tallest helm's top is at 259 */
#define BODY_RADIUS 40.0f
#define BODY_HEIGHT 240.0f
#define WORLD_REACH 1.0e6f   /* no place in the game is as far from the origin */

typedef struct {
    ModelInstance model;
    Entity entity;           /* what Entity_FindMapRecordUnder takes; in no list of the game's */
    CoopSkeleton skeleton;
    CoopMove move;
    CoopWorn worn;           /* what the model was made in */
    enum { FIGURE_NONE, FIGURE_MADE, FIGURE_FAILED } figure;
    u8 shown;                /* CoopBody_Show was called and CoopBody_Hide not */
    u8 act;
    u8 act_count;
    u8 flash_frames;
    f32 stood[3];            /* where it was the last frame, in the world */
} Body;

extern PlayerItemDef weapon_defs[];
extern LevelRecordDef worn_defs[];
extern LevelDef item_name_defs[ITEM_COUNT];
extern f32 identity_matrix[16];
extern int current_map_slot;
extern MapSlot map_slots[2];
extern MapDrawState map_draw_state;

int NativeDraw_Skinned(ModelInstance *model, int kind, const void *owner);
void Model_SetUpSkinned(ModelInstance *model, char **file_cursor, char **memory);
void Model_DrawSkinned(ModelInstance *model);
void ModelTexture_SendForModel(ModelInstance *model);
void Model_UpdateSkinnedBonePoints(ModelInstance *model);
struct MapRecordBounds *Entity_FindMapRecordUnder(Entity *entity);
u32 *Map_GetSlotPacket(int map, int packet);
void sceVu0RotMatrixY(void *out, void *in, f32 angle);
void sceVu0TransMatrix(void *out, void *in, void *move);

/* (static memory: the draws name it by its EE address, which malloc's has not) */
static char models[COOP_BODIES][MODEL_BYTES] __attribute__((aligned(64)));
static char parts[COOP_BODIES][COOP_FIGURE_BONES * sizeof(ModelPart) + 32 * sizeof(Vector4)] __attribute__((aligned(64)));
static Body bodies[COOP_BODIES];

static int in_group(int number, int first_item, int next_item) {
    return number >= ITEM_WORN_INDEX(first_item) && number < ITEM_WORN_INDEX(next_item);
}

int CoopWorn_Valid(const CoopWorn *worn) {
    return worn->weapon < ITEM_WORN_FIRST - ITEM_WEAPON_FIRST && in_group(worn->shield, ITEM_SHIELD_NONE, ITEM_HELM_NONE) &&
           in_group(worn->head, ITEM_HELM_NONE, ITEM_ARMOR_NONE) && in_group(worn->body, ITEM_ARMOR_NONE, ITEM_GAUNTLET_NONE) &&
           in_group(worn->arms, ITEM_GAUNTLET_NONE, ITEM_BOOT_NONE) && in_group(worn->legs, ITEM_BOOT_NONE, ITEM_RING_NONE);
}

/* ---- Making the figure --------------------------------------------------------------------------- */

/* a member of KF4.DAT whole, for the caller to free; NULL: not there, or not a size such a file has */
static uint8_t *read_member(const char *name, size_t *size) {
    u32 lsn, bytes, sectors;
    uint8_t *data;

    if (!port_disc_find_member(name, &lsn, &bytes) || bytes == 0 || bytes > PIECE_BYTES_MOST) {
        port_event("co-op: %s is not on the disc", name);
        return NULL;
    }
    sectors = (bytes + SECTOR_BYTES - 1) / SECTOR_BYTES;
    data = malloc((size_t)sectors * SECTOR_BYTES);
    if (data != NULL && !port_disc_read(lsn, sectors, data)) {
        port_event("co-op: %s could not be read", name);
        free(data);
        data = NULL;
    }
    *size = bytes;
    return data;
}

static int read_stance(CoopSkeleton *skeleton, const CoopWorn *worn) {
    const PlayerItemDef *weapon = &weapon_defs[worn->weapon];
    int stance = weapon->equip_menu_motion; /* (Menu_UpdateEquip's choice) */
    char name[32];
    uint8_t *data;
    size_t size;
    int ok;

    if (weapon->action_handler_index == 0) {
        stance += worn_defs[worn->shield].equip_menu_motion_offset;
    }
    snprintf(name, sizeof(name), "menu/equip/a%03d.mi2", stance);
    data = read_member(name, &size);
    ok = data != NULL && CoopSkeleton_Read(data, size, skeleton);
    free(data);
    skeleton->armed = worn->weapon != 0;
    return ok;
}

/* The weapon's edges as its model has them, for it to be kept clear of the figure's own body */
static void outline(CoopSkeleton *skeleton, int number) {
    CoopOutline holds[2]; /* in the right hand, and a bow in the left */
    CoopPieceFile file = {0};
    char name[32];
    uint8_t *data;
    int i;

    snprintf(name, sizeof(name), "menu/equip/i%04d.mod", number);
    data = read_member(name, &file.size);
    file.data = data;
    if (data == NULL) {
        return;
    }
    for (i = 0; i < 2; i++) {
        const uint8_t *points = NULL;
        uint32_t count = CoopFigure_WeaponPoints(&file, i, &points);
        (void)CoopOutline_Of(points, count, &holds[i]); /* (none: that hand is empty) */
    }
    CoopSkeleton_Outline(skeleton, &holds[0], &holds[1]);
    free(data);
}

/* What it does with the weapon, at the times of the player's own motions of it. Without, it has one blow made up for all */
static void wield(CoopSkeleton *skeleton, const CoopWorn *worn) {
    static const CoopHands hands[] = {COOP_HANDS_ONE, COOP_HANDS_TWO, COOP_HANDS_BOW}; /* by action_handler_index */
    const PlayerItemDef *def = &weapon_defs[worn->weapon];
    const CoopSwingHit hit = {def->draw_ready_frame, def->draw_last_frame};
    const int number = item_name_defs[ITEM_WEAPON_FIRST + worn->weapon].file_number;
    char name[32];
    uint8_t *data;
    size_t size;

    if (def->action_handler_index >= sizeof(hands) / sizeof(hands[0])) {
        return;
    }
    skeleton->shielded = def->action_handler_index == 0 && worn->shield != ITEM_WORN_INDEX(ITEM_SHIELD_NONE);
    snprintf(name, sizeof(name), "item_arm/i%04d.arm", number);
    data = read_member(name, &size);
    if (data != NULL && !CoopSkeleton_Wield(skeleton, data, size, number, hands[def->action_handler_index], hit)) {
        port_event("co-op: no motion to attack with in %s", name);
    }
    free(data);
    if (worn->weapon != 0) {
        outline(skeleton, number);
    }
}

/* the model file and its textures of these things worn, at out; where the textures start, 0: not made */
static size_t make_model(const CoopWorn *worn, const CoopGrips *grips, char *out) {
    /* (an empty hand has a file too, an empty mesh: left out, or the shield's would hide the second weapon) */
    const int items[COOP_PIECE_COUNT] = {
        ITEM_WORN_FIRST + worn->legs, ITEM_WORN_FIRST + worn->body, ITEM_WORN_FIRST + worn->head, ITEM_WORN_FIRST + worn->arms,
        worn->weapon != 0 ? ITEM_WEAPON_FIRST + worn->weapon : 0,
        worn->shield != ITEM_WORN_INDEX(ITEM_SHIELD_NONE) && weapon_defs[worn->weapon].action_handler_index == 0 ? ITEM_WORN_FIRST + worn->shield : 0,
    };
    CoopPieceFile files[COOP_PIECE_COUNT] = {{0}};
    uint8_t *data[COOP_PIECE_COUNT] = {0};
    size_t textures_at = 0;
    int i, ok = 1;

    for (i = 0; i < COOP_PIECE_COUNT && ok; i++) {
        char name[32];
        if (items[i] == 0) {
            continue;
        }
        snprintf(name, sizeof(name), "menu/equip/i%04d.mod", (int)item_name_defs[items[i]].file_number);
        data[i] = read_member(name, &files[i].size);
        files[i].data = data[i];
        ok = data[i] != NULL;
    }
    if (ok && CoopFigure_Build(files, grips, (uint8_t *)out, MODEL_BYTES, &textures_at) == 0) {
        port_event("co-op: a player's figure could not be made (weapon %d, shield %d, head %d, body %d, arms %d, legs %d)", worn->weapon,
                   worn->shield, worn->head, worn->body, worn->arms, worn->legs);
        textures_at = 0;
    }
    for (i = 0; i < COOP_PIECE_COUNT; i++) {
        free(data[i]);
    }
    return textures_at;
}

static void make_figure(Body *body, int index, const CoopWorn *worn) {
    char *file = models[index], *work = parts[index];
    CoopGrips grips;
    size_t textures_at;

    body->worn = *worn;
    body->figure = FIGURE_FAILED;
    port_dma_wait(1); /* (the last frame's list points into models[index], and its thread may be reading it still) */
    if (!read_stance(&body->skeleton, worn)) {
        return;
    }
    wield(&body->skeleton, worn);
    grips = CoopGrips_Of(item_name_defs[ITEM_WEAPON_FIRST + worn->weapon].file_number, body->skeleton.swing.hands, body->skeleton.shielded);
    textures_at = make_model(worn, &grips, models[index]);
    if (textures_at == 0) {
        return;
    }
    memset(&body->model, 0, sizeof(body->model));
    memset(&body->entity, 0, sizeof(body->entity));
    memset(parts[index], 0, sizeof(parts[index]));
    Model_SetUpSkinned(&body->model, &file, &work);
    body->model.texture_data = (sptr)(models[index] + textures_at);
    body->model.scale_x = body->model.scale_y = body->model.scale_z = FIGURE_SCALE;
    body->model.scale_w = 1.0f;
    body->model.radius = BODY_HEIGHT;
    body->entity.model = (EntityModel *)&body->model;
    body->entity.pool_slot_index = -1;
    body->entity.work_area_index = -1;
    body->entity.collision_radius = BODY_RADIUS;
    body->entity.collision_height = BODY_HEIGHT;
    body->entity.height = BODY_HEIGHT;
    body->entity.model_alpha = 0x80;
    body->figure = FIGURE_MADE;
}

/* ---- Showing it ---------------------------------------------------------------------------------- */

static int pose_valid(const CoopBodyPose *pose) {
    int axis;

    for (axis = 0; axis < 3; axis++) {
        if (!(fabsf(pose->position[axis]) < WORLD_REACH)) { /* (a NaN too) */
            return 0;
        }
    }
    return pose->act < COOP_ACT_COUNT && fabsf(pose->heading) < 7.0f && fabsf(pose->look) < 7.0f && fabsf(pose->act_frame) < 1000.0f && CoopWorn_Valid(&pose->worn);
}

int CoopBody_Show(int index, const CoopBodyPose *pose) {
    Body *body;

    if (index < 0 || index >= COOP_BODIES || !pose_valid(pose)) {
        return 0;
    }
    body = &bodies[index];
    if (body->figure == FIGURE_NONE || memcmp(&body->worn, &pose->worn, sizeof(body->worn)) != 0) {
        make_figure(body, index, &pose->worn);
    }
    if (body->figure != FIGURE_MADE) {
        body->shown = 0;
        return 0;
    }
    body->model.position.x = pose->position[0];
    body->model.position.y = pose->position[1];
    body->model.position.z = pose->position[2];
    body->model.position.w = 1.0f;
    body->model.rotation.y = pose->heading;
    if (!body->shown) { /* (a swing made before it was seen is over) */
        memset(&body->move, 0, sizeof(body->move));
        memcpy(body->stood, pose->position, sizeof(body->stood));
        CoopMove_Begin(&body->move, pose->act == COOP_ACT_DOWN ? COOP_ACT_DOWN : COOP_ACT_NONE);
    } else if (body->act != pose->act || body->act_count != pose->act_count) {
        CoopMove_Begin(&body->move, pose->act);
    }
    CoopMove_Told(&body->move, pose->act_frame);
    CoopMove_Look(&body->move, pose->look);
    body->act = pose->act;
    body->act_count = pose->act_count;
    if (pose->flash) {
        body->flash_frames = FLASH_FRAMES;
    }
    body->shown = 1;
    return 1;
}

void CoopBody_Hide(int index) {
    if (index >= 0 && index < COOP_BODIES) {
        bodies[index].shown = 0;
    }
}

void CoopBodies_HideAll(void) {
    int i;

    for (i = 0; i < COOP_BODIES; i++) {
        CoopBody_Hide(i);
    }
}

static void light(Body *body) {
    MapRecord *record = body->entity.map_record;
    int slot = (int)(record->record_flags >> 27) & 1;

    body->model.fog_block = &map_draw_state.fog_blocks[slot][record->draw_block_index];
    body->model.light_block = (sptr)&map_draw_state.light_blocks[slot][record->light_block_index];
    body->model.texture_packet_3 = (sptr)Map_GetSlotPacket(slot, 3);
    body->model.texture_packet_5 = (sptr)Map_GetSlotPacket(slot, 5);
}

/* the turn of the model about y: the figure faces -z, a heading of 0 looks along +z */
static f32 facing(const Body *body) {
    f32 heading = body->model.rotation.y;

    return heading > 0.0f ? heading - 3.14159265f : heading + 3.14159265f;
}

static void move_on(Body *body) {
    const f32 place[3] = {body->model.position.x, body->model.position.y, body->model.position.z};
    f32 travel[3];
    int i;

    for (i = 0; i < 3; i++) {
        travel[i] = (place[i] - body->stood[i]) / FIGURE_SCALE;
        body->stood[i] = place[i];
    }
    CoopMove_Step(&body->move, &body->skeleton, travel, facing(body), GAME_FRAMES_A_SECOND);
}

static void pose_model(Body *body) {
    float bones[COOP_FIGURE_BONES][16], sized[16];
    int i;

    CoopMove_Matrices(&body->move, &body->skeleton, bones);
    for (i = 0; i < COOP_FIGURE_BONES; i++) {
        memcpy(body->model.parts[i].matrix, bones[i], sizeof(bones[i]));
    }
    memcpy(sized, identity_matrix, sizeof(sized));
    sized[0] = sized[5] = sized[10] = FIGURE_SCALE;
    sceVu0RotMatrixY(body->model.model_matrix, sized, facing(body));
    sceVu0TransMatrix(body->model.model_matrix, body->model.model_matrix, &body->model.position);
    Model_UpdateSkinnedBonePoints(&body->model);
}

void CoopBodies_Update(void) {
    int i;

    for (i = 0; i < COOP_BODIES; i++) {
        Body *body = &bodies[i];

        if (!body->shown) {
            continue;
        }
        body->entity.group_id = (char)(current_map_slot & 1);
        body->entity.map_record = Entity_FindMapRecordUnder(&body->entity);
        if (body->entity.map_record == NULL) {
            continue;
        }
        move_on(body);
        if (body->flash_frames != 0) {
            body->flash_frames--;
        }
        light(body);
        pose_model(body);
    }
}

static int drawable(const Body *body) {
    return body->shown && body->entity.map_record != NULL && map_slots[body->entity.group_id & 1].loaded;
}

void CoopBodies_Draw(void) {
    int i;

    for (i = 0; i < COOP_BODIES; i++) {
        Body *body = &bodies[i];
        int hit = body->flash_frames != 0;

        if (!drawable(body)) {
            continue;
        }
        body->model.colour_red = hit ? 255.0f : 128.0f; /* (Entity_DrawAll's colours) */
        body->model.colour_green = body->model.colour_blue = hit ? 64.0f : 128.0f;
        body->model.alpha = 128.0f;
        ModelTexture_SendForModel(&body->model);
        if (!port_native_draw(PORT_ND_SKINNED) || !NativeDraw_Skinned(&body->model, 5, &body->model)) { /* 5: RD_KIND_ENTITY */
            Model_DrawSkinned(&body->model);
        }
    }
}

int CoopBody_NamePoint(int index, f32 point[4]) {
    const Body *body;

    if (index < 0 || index >= COOP_BODIES || !drawable(&bodies[index])) {
        return 0;
    }
    body = &bodies[index];
    point[0] = body->model.position.x;
    point[1] = body->model.position.y - NAME_HEIGHT;
    point[2] = body->model.position.z;
    point[3] = 1.0f;
    return 1;
}
