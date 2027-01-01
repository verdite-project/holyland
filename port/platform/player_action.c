/* What the player is doing, for the reticle (port/include/port/player_action.h), in one atomic word so that it is read
   whole */
#include <math.h>
#include <stdatomic.h>

#include "port/player_action.h"

/* bits 0-11 the power gauge, 12-23 the magic gauge, 24-27 the school, 28-30 the flags, then a byte for each count */
#define GAUGE_FULL 0xFFF
#define MAGIC_SHIFT 12
#define SCHOOL_SHIFT 24
#define AFFORDABLE_BIT 28
#define HELD_BIT 29
#define IN_CONTROL_BIT 30
#define CASTS_SHIFT 32
#define ATTACKS_SHIFT 40
#define FRAMES_SHIFT 48

static _Atomic uint64_t told = (uint64_t)PORT_SCHOOL_NONE << SCHOOL_SHIFT;

static uint64_t gauge_bits(float gauge) {
    return (uint64_t)lroundf((gauge > 0 ? fminf(gauge, 1) : 0) * GAUGE_FULL);
}
static uint64_t flag_bit(int on, int bit) {
    return (uint64_t)(on != 0) << bit;
}

void port_player_action_set(PortPlayerAction a) {
    atomic_store(&told, gauge_bits(a.power) | gauge_bits(a.magic) << MAGIC_SHIFT | (uint64_t)a.school << SCHOOL_SHIFT |
                            flag_bit(a.affordable, AFFORDABLE_BIT) | flag_bit(a.held, HELD_BIT) |
                            flag_bit(a.in_control, IN_CONTROL_BIT) | (uint64_t)a.casts << CASTS_SHIFT |
                            (uint64_t)a.attacks << ATTACKS_SHIFT | (uint64_t)a.frames << FRAMES_SHIFT);
}

PortPlayerAction port_player_action(void) {
    const uint64_t word = atomic_load(&told);

    return (PortPlayerAction){.frames = (uint8_t)(word >> FRAMES_SHIFT),
                              .attacks = (uint8_t)(word >> ATTACKS_SHIFT),
                              .casts = (uint8_t)(word >> CASTS_SHIFT),
                              .in_control = (int)(word >> IN_CONTROL_BIT & 1),
                              .power = (float)(word & GAUGE_FULL) / GAUGE_FULL,
                              .magic = (float)(word >> MAGIC_SHIFT & GAUGE_FULL) / GAUGE_FULL,
                              .school = (PortSchool)(word >> SCHOOL_SHIFT & 0xF),
                              .affordable = (int)(word >> AFFORDABLE_BIT & 1),
                              .held = (int)(word >> HELD_BIT & 1)};
}
