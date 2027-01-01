/* Running by how far a trigger is pulled (port/sdk/run_pull.c): a trigger bound to Run (hold) runs from the start of its
   pull, a little faster than walking at first and at the game's running speed near the end. Trigger Press Point does not
   count for it. Every other way to run (a key, a button, the action button, run toggled) is the full run, as on the PS2. */
#ifndef PORT_RUN_PULL_H
#define PORT_RUN_PULL_H

#define RUN_PULL_FULL 100

/* How much of the run a trigger asks for, in percent: 0 (not running) to RUN_PULL_FULL, from SDL's axis value (0 at rest,
   32767 pulled all the way) */
int run_pull_percent(int axis);

/* The top speed's multiplier at `percent` of the run, `full` being the game's own for running: 1 at 0, exactly `full` at
   RUN_PULL_FULL */
float run_pull_speed(int percent, float full);

/* What running takes from a gauge each frame at `percent` of the run, `full` being the game's own: in proportion, never
   nothing while running, exactly `full` at RUN_PULL_FULL */
int run_pull_drain(int percent, int full);

#endif
