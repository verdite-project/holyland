/* (coop_rules.h) */
#include "coop_rules.h"

static const int added_percent[PORT_COOP_ENEMY_HEALTH_COUNT] = {0, 25, 50, 100}; /* for each player after the first */
static const uint32_t wait_seconds[PORT_COOP_LONGEST_WAIT_COUNT] = {10, 30, 60};

int CoopRules_Damage(PortCoopEnemyHealth health, int players, int damage, uint16_t *carry) {
    int percent, hundredths;

    if (health >= PORT_COOP_ENEMY_HEALTH_COUNT || players < 2 || added_percent[health] == 0) {
        return damage;
    }
    percent = 100 + added_percent[health] * (players - 1);
    hundredths = damage * 100 + *carry;
    *carry = (uint16_t)(hundredths % percent);
    return hundredths / percent;
}

uint32_t CoopRules_LongestWaitVblanks(PortCoopLongestWait wait) {
    return 60 * wait_seconds[wait < PORT_COOP_LONGEST_WAIT_COUNT ? wait : PORT_COOP_WAIT_30];
}
