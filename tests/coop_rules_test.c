/* coop_rules_test: what the host's rules come to (game/coop_rules.h) */
#include <stdio.h>
#include <stdlib.h>

#include "coop_rules.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))

/* How many hits of `damage` a creature of `hit_points` takes */
static int hits(PortCoopEnemyHealth health, int players, int damage, int hit_points) {
    uint16_t carry = 0;
    int count = 0;

    while (hit_points > 0) {
        hit_points -= CoopRules_Damage(health, players, damage, &carry);
        CHECK(++count < 100000);
    }
    return count;
}

int main(void) {
    uint16_t carry = 0;

    CHECK(CoopRules_Damage(PORT_COOP_HEALTH_NORMAL, 4, 37, &carry) == 37);
    CHECK(CoopRules_Damage(PORT_COOP_HEALTH_100, 1, 37, &carry) == 37 && carry == 0);
    CHECK(hits(PORT_COOP_HEALTH_NORMAL, 4, 10, 200) == 20);
    CHECK(hits(PORT_COOP_HEALTH_25, 2, 10, 200) == 25);
    CHECK(hits(PORT_COOP_HEALTH_50, 3, 10, 200) == 40);
    CHECK(hits(PORT_COOP_HEALTH_100, 4, 10, 200) == 80);
    CHECK(hits(PORT_COOP_HEALTH_100, 4, 1, 50) == 200); /* (the lightest hits add up too) */
    CHECK(CoopRules_Damage(PORT_COOP_HEALTH_100, 4, 9999, &carry) <= 9999);
    CHECK(CoopRules_LongestWaitVblanks(PORT_COOP_WAIT_10) == 600 && CoopRules_LongestWaitVblanks(PORT_COOP_WAIT_60) == 3600);
    CHECK(CoopRules_LongestWaitVblanks(PORT_COOP_LONGEST_WAIT_COUNT) == 1800);
    CHECK(CoopRules_Hurt(PORT_COOP_DAMAGE_NORMAL, 4, 37) == 37 && CoopRules_Hurt(PORT_COOP_DAMAGE_50, 1, 37) == 37);
    CHECK(CoopRules_Hurt(PORT_COOP_DAMAGE_10, 2, 100) == 110 && CoopRules_Hurt(PORT_COOP_DAMAGE_25, 3, 100) == 150);
    CHECK(CoopRules_Hurt(PORT_COOP_DAMAGE_50, 4, 100) == 250 && CoopRules_Hurt(PORT_COOP_DAMAGE_50, 4, 1) == 2);
    CHECK(CoopRules_Hurt(PORT_COOP_ENEMY_DAMAGE_COUNT, 4, 37) == 37);
    return 0;
}
