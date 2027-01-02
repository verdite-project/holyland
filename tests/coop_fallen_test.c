/* coop_fallen_test: whom a fallen player watches, when it stands up again, and when all are down (game/coop_fallen.h) */
#include <stdio.h>
#include <stdlib.h>

#include "coop_fallen.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))

int main(void) {
    const float here[3] = {0, 0, 0};
    CoopMember party[3] = {
        {.peer = 11, .heard = 1, .map = 5},
        {.peer = 12, .heard = 1, .map = 9, .place = {500, 0, 0}},
        {.peer = 13, .heard = 1, .map = 9, .place = {0, 0, -100}},
    };

    CHECK(CoopFallen_Watched(party, 3, 0, 9, here) == 13);  /* the nearest on the map */
    CHECK(CoopFallen_Watched(party, 3, 12, 9, here) == 12); /* the one watched already */
    CHECK(CoopFallen_Watched(party, 3, 0, 7, here) == 11);  /* none there: the first */
    CHECK(CoopFallen_Next(party, 3, 11) == 12 && CoopFallen_Next(party, 3, 13) == 11);
    CHECK(CoopFallen_Next(party, 3, 99) == 11); /* the one watched has left */
    CHECK(!CoopFallen_AllDown(party, 3));

    party[2].down = 1;
    CHECK(CoopFallen_Watched(party, 3, 13, 9, here) == 12);
    party[1].heard = 0; /* a lost connection is not seen through, and is not a fall */
    CHECK(CoopFallen_Watched(party, 3, 12, 9, here) == 11);
    CHECK(CoopFallen_Next(party, 3, 11) == 11);
    party[0].down = 1;
    CHECK(CoopFallen_Watched(party, 3, 11, 9, here) == 0 && CoopFallen_Next(party, 3, 11) == 0);
    CHECK(!CoopFallen_AllDown(party, 3));
    party[1].heard = party[1].down = 1;
    CHECK(CoopFallen_AllDown(party, 3));
    CHECK(CoopFallen_AllDown(party, 0) && CoopFallen_Watched(party, 0, 11, 9, here) == 0 && CoopFallen_Next(party, 0, 11) == 0);

    CHECK(!CoopFallen_Returns(COOP_FALLEN_LEAST_VBLANKS - 1, 600, 0));
    CHECK(CoopFallen_Returns(COOP_FALLEN_LEAST_VBLANKS, 600, 0));
    CHECK(!CoopFallen_Returns(599, 600, 1) && CoopFallen_Returns(600, 600, 1));
    return 0;
}
