/* coop_turn.h: PC-only. Turns of a co-op figure's bones as unit quaternions (x, y, z, w), which blend from any one to
   any other the short way round; and the same as the rows of a bone's matrix (sceVu0's: where each axis goes). Pure. */
#ifndef COOP_TURN_H
#define COOP_TURN_H

typedef struct {
    float x, y, z, w;
} CoopTurn;

CoopTurn CoopTurn_None(void);
CoopTurn CoopTurn_About(const float axis[3], float angle); /* a unit axis */
CoopTurn CoopTurn_Of(const float bone[16]);                /* its rows may be of any length but 0 */
void CoopTurn_Put(CoopTurn turn, float bone[16]);          /* the rows; the place stays */
CoopTurn CoopTurn_Then(CoopTurn first, CoopTurn second);
CoopTurn CoopTurn_Back(CoopTurn turn);
CoopTurn CoopTurn_Between(CoopTurn from, CoopTurn to, float part);
CoopTurn CoopTurn_FromTo(const float from[3], const float to[3]); /* the least that takes one way, a unit long, to another */
void CoopTurn_Apply(CoopTurn turn, const float v[3], float out[3]);

#endif
