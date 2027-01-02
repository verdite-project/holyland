/* coop_shots.h: PC-only. The shots of creatures in a co-op room. The machine that runs a creature tells the others of each shot as it
   launches it, and they launch the same one from where it was: a shot aimed at one player is seen by all, and hits whoever
   stands in its way, each judged on their own machine. The game's thread. */
#ifndef COOP_SHOTS_H
#define COOP_SHOTS_H

#include "common.h"
#include "entity/entity.h"

/* A shot another machine told of, by the creature as it is shown here (coop.c's puppet) */
void CoopShots_Launch(Entity *entity, int magic, const f32 place[3], f32 pitch, f32 heading);
/* Whether the shot being launched now is one of those, not to be told again */
int CoopShots_Launching(void);

#endif
