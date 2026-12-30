/* achievement_memory.c: PC-only. What RetroAchievements' conditions read of the PS2 game's memory, from the port's own
   variables (port/include/port/achievements.h). The addresses are the North American release's
   (decomp/config/symbol_addrs.txt), which the site's set is made for; every disc plays that release's code here.

   A variable the site asks for that is not in the table is logged once and reads as not there, which leaves the
   achievements that need it out: add its row. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "core/game.h"
#include <libgraph.h>
#include "gfx/gs.h"
#include "player/player.h"
#include "port/achievements.h"

extern GsDoubleBuffer game_dbuff;
extern u8 map_script_flags[0x2000];
extern u8 story_flags[0x40];
extern u8 map_entry_counters[0x80][0x40];
extern u8 map_item_pickup_counts[0x2000];
extern u16 spell_experience[6][5];
extern u8 spell_levels[6][5];
extern LevelRecord weapon_level_records[70];
extern u8 item_counts[380];
extern PlayerState player_state;

/* From its first pointer on, 8 bytes wide here, PlayerState is not laid out as the PS2's: not in the table */
#define PLAYER_STATE_SAME 0x204
_Static_assert(offsetof(PlayerState, level) == 0x54 && offsetof(PlayerState, turn_speed) == 0x1BC &&
                   offsetof(PlayerState, stepped_on_entity) >= PLAYER_STATE_SAME &&
                   offsetof(PlayerState, stepped_on_entity) < PLAYER_STATE_SAME + 8,
               "PlayerState is laid out as the PS2's up to its first pointer");
_Static_assert(sizeof(LevelRecord) == 0x22, "LevelRecord is laid out as the PS2's");

static const struct {
    uint32_t address, bytes;
    const void *variable;
} regions[] = {
    {0x00349690, 0x2000, map_script_flags},
    {0x0034B690, 0x40, story_flags},
    {0x00354928, 0x2000, map_entry_counters},
    {0x00356928, 0x2000, map_item_pickup_counts},
    {0x00367940, 0x3C, spell_experience},
    {0x00367980, 0x1E, spell_levels},
    {0x003679A0, 0x94C, weapon_level_records},
    {0x00369830, 0x17C, item_counts},
    {0x00413F80, PLAYER_STATE_SAME, &player_state},
    {0x00432E20, 0x8, &game_dbuff.clear0.rgbaq},
};

uint32_t port_achievement_memory(uint32_t address, uint8_t *to, uint32_t bytes) {
    static int logged;
    unsigned i;

    for (i = 0; i < sizeof(regions) / sizeof(regions[0]); i++) {
        uint32_t at = address - regions[i].address;

        /* (reads are of 4 aligned bytes, which can end past a variable's last: those bytes are zeros) */
        if (address >= regions[i].address && at < regions[i].bytes) {
            uint32_t there = regions[i].bytes - at < bytes ? regions[i].bytes - at : bytes;

            memcpy(to, (const uint8_t *)regions[i].variable + at, there);
            memset(to + there, 0, bytes - there);
            return bytes;
        }
    }
    if (logged < 32) {
        logged++;
        fprintf(stderr, "[achievements] nothing known at 0x%08X (%u bytes)\n", (unsigned)address, (unsigned)bytes);
    }
    return 0;
}
