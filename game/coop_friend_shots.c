/* PC-only: see coop_friend_shots.h. */
#include "coop_friend_shots.h"

#include <string.h>

#include "coop_banks.h"
#include "coop_places.h"
#include "entity/entity.h"
#include "item/item.h"
#include "player/player.h"

#define WEAPONS (ITEM_WORN_FIRST - ITEM_WEAPON_FIRST)
#define SPELLS 91            /* the magic table's rows before those of weapons */
#define ARROWS_KEPT 8
#define SHOTS_KEPT 16
#define BOW_HANDLER 2        /* PlayerItemDef.action_handler_index */
#define ARROW_REACH 600.0f   /* a bow's tip is no further from who holds it */
#define EFFECTS_MOST (EFFECT_COUNT / 2) /* of all friends when a cast begins (the largest spell grows to some 150): the pool is
                                           the whole game's */

extern PlayerItemDef weapon_defs[];
extern FxTableEntry fx_table[];
extern EffectActor effect_pool[];
extern u32 weapon_sound_pairs[14]; /* a weapon, and the magic its sound 3 goes with */

typedef struct {
    f32 place[4], angles[4];
} Kept;

/* What the effects know a friend by: the address of its `as_owner`, which is none of the map's entities, and so nothing of the
   game's finds, moves or hits it */
typedef struct {
    Entity as_owner;
    u64 peer;            /* 0: not shown */
    int weapon;
    Vector4 place, rotation;
    PlayerShot shots[SHOTS_KEPT];
    Kept arrows[ARROWS_KEPT]; /* (an effect keeps a pointer to where it began) */
    int next_shot, next_arrow;
} Friend;

static Friend friends[COOP_FRIENDS];

static Friend *friend_of(const void *owner) {
    int i;

    for (i = 0; i < COOP_FRIENDS; i++) {
        if (owner == &friends[i].as_owner) {
            return &friends[i];
        }
    }
    return NULL;
}

static void set(Vector4 *to, f32 x, f32 y, f32 z, f32 w) {
    to->x = x;
    to->y = y;
    to->z = z;
    to->w = w;
}

/* ---- Where they are ---- */

void CoopFriendShots_Follow(int friend, u64 peer, const f32 place[3], f32 pitch, f32 heading, int weapon) {
    Friend *it = &friends[friend];

    if (it->peer != peer) {
        CoopFriendShots_End(friend);
        it->peer = peer;
    }
    it->weapon = weapon;
    set(&it->place, place[0], place[1], place[2], 1.0f);
    set(&it->rotation, pitch, heading, 0.0f, 0.0f);
}

void CoopFriendShots_End(int friend) {
    if (friends[friend].peer != 0) {
        friends[friend].peer = 0;
        Effect_FreeForOwner(&friends[friend].as_owner);
    }
}

void CoopFriendShots_EndAll(void) {
    int i;

    for (i = 0; i < COOP_FRIENDS; i++) {
        CoopFriendShots_End(i);
    }
}

/* ---- What they cast ---- */

static int of_a_bow(int magic) {
    int i;

    for (i = 0; i < WEAPONS; i++) {
        if (weapon_defs[i].action_handler_index == BOW_HANDLER && weapon_defs[i].second_magic_id == magic) {
            return 1;
        }
    }
    return 0;
}

static int of_a_weapon(int magic) {
    int i;

    for (i = 0; i < WEAPONS; i++) {
        if (weapon_defs[i].first_magic_id == magic || weapon_defs[i].second_magic_id == magic) {
            return 1;
        }
    }
    return 0;
}

/* (creatures' rows begin effects that follow the joints of a model, which a friend's owner has not; and what an item or a spell
   does to the player alone is no shot) */
static int castable(int magic) {
    return magic > 0 && magic < 0x100 && (magic < SPELLS || of_a_weapon(magic)) && fx_table[magic].item_menu_magic == 0;
}

static int effects_of_friends(void) {
    int i, count = 0;

    for (i = 0; i < EFFECT_COUNT; i++) {
        count += (effect_pool[i].flags & EFFECT_FLAG_LIVE) && friend_of(effect_pool[i].owner_entity) != NULL;
    }
    return count;
}

static Kept *keep_arrow(Friend *it, const CoopFriendShot *shot) {
    Kept *kept = &it->arrows[it->next_arrow];

    it->next_arrow = (it->next_arrow + 1) % ARROWS_KEPT;
    *kept = (Kept){{shot->place[0], shot->place[1], shot->place[2], 1.0f}, {shot->pitch, shot->heading, 0.0f, 0.0f}};
    return kept;
}

static PlayerShot *make_shot(Friend *it, const CoopFriendShot *shot, int arrow) {
    PlayerShot *made = &it->shots[it->next_shot];

    it->next_shot = (it->next_shot + 1) % SHOTS_KEPT;
    memset(made, 0, sizeof(*made));
    made->is_magic_shot = !arrow;
    made->magic_id = (u16)shot->magic;
    made->strength_gauge = (u16)shot->strength;
    made->weapon_index = (s16)it->weapon;
    return made;
}

int CoopFriendShots_Launch(int friend, const CoopFriendShot *shot) {
    Friend *it = &friends[friend];
    Vector4 *from = &it->place, *angles = &it->rotation;
    int arrow;

    if (it->peer == 0 || !castable(shot->magic) || effects_of_friends() >= EFFECTS_MOST) {
        return 0;
    }
    arrow = of_a_bow(shot->magic);
    if (arrow) {
        Kept *kept;

        if (!(CoopPlace_Distance(shot->place, &it->place.x) < ARROW_REACH)) {
            return 0;
        }
        kept = keep_arrow(it, shot);
        from = (Vector4 *)kept->place;
        angles = (Vector4 *)kept->angles;
    } else {
        CoopBanks_Want(COOP_BANK_SPELL, shot->magic);
        set(&it->rotation, shot->pitch, shot->heading, 0.0f, 0.0f); /* (cast at a pointer, it leaves another way than its caster looks) */
    }
    return Effect_Spawn(fx_table[shot->magic].effect_id, from, angles, &it->as_owner, (u16)shot->magic, make_shot(it, shot, arrow)) != -1;
}

/* ---- For the effects ---- */

int CoopFriendShots_Owns(const void *owner) {
    return friend_of(owner) != NULL;
}

Vector4 *CoopFriendShots_Place(const EffectActor *effect) {
    Friend *it = friend_of(effect->owner_entity);

    return it != NULL ? &it->place : NULL;
}

Vector4 *CoopFriendShots_Rotation(const EffectActor *effect) {
    Friend *it = friend_of(effect->owner_entity);

    return it != NULL ? &it->rotation : NULL;
}

int CoopFriendShots_Weapon(const EffectActor *effect) {
    const Friend *it = friend_of(effect->owner_entity);

    return it != NULL ? it->weapon : -1;
}

int CoopFriendShots_Strength(const EffectActor *effect) {
    const PlayerShot *shot = effect->owner;

    return CoopFriendShots_Owns(effect->owner_entity) && shot != NULL ? shot->strength_gauge : 0;
}

void CoopFriendShots_PlaySpell(const EffectActor *effect) {
    CoopBanks_Play(COOP_BANK_SPELL, effect->effect_param, effect->def->sound_id, &effect->model->position.x);
}

static int weapon_sounds(u32 weapon, const EffectActor *effect) {
    int i;

    if (effect->def->radius_half != 3) {
        return effect->def->radius_half == 2;
    }
    for (i = 0; i < 14; i += 2) {
        if (weapon_sound_pairs[i] == weapon && weapon_sound_pairs[i + 1] == effect->effect_param) {
            return 1;
        }
    }
    return 0;
}

void CoopFriendShots_PlayWeapon(const EffectActor *effect) {
    const int weapon = CoopFriendShots_Weapon(effect);

    if (weapon >= 0 && weapon_sounds((u32)weapon, effect)) {
        CoopBanks_Play(COOP_BANK_WEAPON, weapon, effect->def->radius_half, &effect->model->position.x);
    }
}
