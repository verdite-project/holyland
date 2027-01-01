/* player_action.c: PC-only. Tells the pointer's reticle what the player is doing (port/include/port/player_action.h), once
   a game frame from GameLoop_DrawFrame. Only reads the game's state. */
#include "common.h"
#include "core/game.h"
#include "effect/effect.h"
#include "player/player.h"
#include "port/platform.h"
#include "port/player_action.h"

extern PlayerState player_state;
extern GameStatus game_status;
extern FxTableEntry fx_table[];

#define GAUGE_FULL 5000
#define SPELLS_A_SCHOOL 15
#define FIRST_HELD_SPELL 7 /* Player_HoldMagic's: Flame, at its three levels */
#define LAST_HELD_SPELL 9
#define GAP_VBLANKS 30 /* no game frame for half a second: play starts again, and an empty gauge is no cast */

static PortSchool school_of(int spell) {
    return spell >= 1 && spell <= SPELLS_A_SCHOOL * PORT_SCHOOL_COUNT ? (PortSchool)((spell - 1) / SPELLS_A_SCHOOL)
                                                                     : PORT_SCHOOL_NONE;
}

/* Player_HoldMagic keeps the gauge empty and its wait at the full length for as long as the button is held */
static int is_held(int spell) {
    return spell >= FIRST_HELD_SPELL && spell <= LAST_HELD_SPELL && player_state.magic_gauge == 0 &&
           player_state.magic_gauge_delay + 1 >= fx_table[spell].gauge_refill_delay;
}

void PlayerAction_Tell(void) {
    static struct {
        unsigned long long vblank;
        s32 magic_gauge;
        u8 attack_step;
        u8 frames, attacks, casts;
    } last;
    const unsigned long long now = port_vblank_count();
    const int played_on = now - last.vblank < GAP_VBLANKS;
    const int spell = player_state.charging_magic;
    const PortSchool school = school_of(spell);

    /* (a cast empties the full gauge at once: Player_CastMagic) */
    if (played_on && last.magic_gauge >= GAUGE_FULL && player_state.magic_gauge < GAUGE_FULL) {
        last.casts++;
    }
    if (played_on && last.attack_step == 0 && player_state.item_action_step != 0) {
        last.attacks++;
    }
    last.frames++;
    last.vblank = now;
    last.magic_gauge = player_state.magic_gauge;
    last.attack_step = player_state.item_action_step;
    port_player_action_set((PortPlayerAction){
        .frames = last.frames,
        .attacks = last.attacks,
        .casts = last.casts,
        .in_control = game_status.player_control != 0 && player_state.death_timer == 0,
        .power = (float)player_state.power_gauge / GAUGE_FULL,
        .magic = (float)player_state.magic_gauge / GAUGE_FULL,
        .school = school,
        .affordable = school != PORT_SCHOOL_NONE && player_state.mp_now >= fx_table[spell].mp_cost,
        .held = is_held(spell),
    });
}
