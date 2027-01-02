/* magic_aim.c: PC-only. Magic cast at a reticle (game/magic_aim.h). */
#include "common.h"
#include "core/game.h"
#include "effect/effect.h"
#include "entity/entity.h"
#include "player/player.h"
#include "port/host.h"
#include "port/pad_aim.h"
#include "aim_angles.h"
#include "coop_friend_shots.h"
#include "hud_packet.h"
#include "magic_aim.h"

extern PlayerState player_state;
extern GameStatus game_status;
extern CameraState camera_state;

#define VIEW_DISTANCE 512.0f /* GameLoop_SetCamera's: the picture's pixels a unit away, at a field of 1 */
#define STEEPEST 1.012291f   /* as far up or down as the player can look (Player_CastMagic) */

static Vector4 rotation; /* in use once magic has been cast at a reticle */

/* The reticle's angles; 0 when there is none */
static int reticle_angles(AimAngles *angles) {
    const float field = VIEW_DISTANCE * port_fov_scale();
    const ViewSpan span = {HUD_WIDTH / 2.0f / (field * port_widescreen_squeeze()), HUD_HEIGHT / 2.0f / field};
    float x, y;

    if (game_status.camera_mode != 0 || !port_pad_aim(&x, &y)) {
        return 0;
    }
    *angles = aim_angles(x, y, (AimAngles){camera_state.pitch, camera_state.yaw}, span);
    angles->pitch = angles->pitch > STEEPEST ? STEEPEST : angles->pitch < -STEEPEST ? -STEEPEST : angles->pitch;
    return 1;
}

void MagicAim_Update(void) {
    AimAngles angles;

    rotation = player_state.rotation;
    if (reticle_angles(&angles)) {
        rotation.x = angles.pitch;
        rotation.y = angles.heading;
    }
}

Vector4 *MagicAim_CastRotation(void) {
    AimAngles angles;

    if (!reticle_angles(&angles)) {
        return &player_state.rotation;
    }
    MagicAim_Update();
    return &rotation;
}

Vector4 *MagicAim_EffectPlace(const EffectActor *effect) {
    Vector4 *friends = CoopFriendShots_Place(effect);

    return friends != NULL ? friends : (Vector4 *)&player_state.position;
}

Vector4 *MagicAim_CasterRotation(const EffectActor *effect) {
    Vector4 *friends = CoopFriendShots_Rotation(effect);

    return friends != NULL ? friends : &player_state.rotation;
}

Vector4 *MagicAim_EffectRotation(const EffectActor *effect) {
    const PlayerShot *shot = effect->owner;

    if (effect->owner_entity != (Entity *)&player_state || shot == NULL || shot->is_magic_shot != 1) {
        return MagicAim_CasterRotation(effect);
    }
    return MagicAim_CastRotation();
}
