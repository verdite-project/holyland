/* coop_leg.h: PC-only. A leg bent at the knee so that its ankle is where the foot has to be. Pure. */
#ifndef COOP_LEG_H
#define COOP_LEG_H

/* The matrices (as sceVu0's: rows are the axes, then the place) of a leg's three bones, turned so that the ankle comes to
   `ankle`, or as near as the leg is long, with the knee on the side `knee_way` points to. The thigh's place stays; the
   foot is carried along and keeps its turn. */
void CoopLeg_Reach(float thigh[16], float shin[16], float foot[16], const float ankle[3], const float knee_way[3]);

/* The way the knee points from the line between hip and ankle; not a unit's length, 0 for a straight leg */
void CoopLeg_KneeWay(const float thigh[16], const float shin[16], const float foot[16], float way[3]);

#endif
