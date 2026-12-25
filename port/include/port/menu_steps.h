/* A held direction as steps of a menu's cursor (game/menu_steps.c): one step as it is pressed, then, held on, a
   step every so often. The game's own stepped as the direction was let go, and dropped a tap that came within ten
   frames of the last step (issue 396).

   Plain values, no state of its own; called by the patched ui/menu_draw.c on the game's thread. */
#ifndef PORT_MENU_STEPS_H
#define PORT_MENU_STEPS_H

#ifdef __cplusplus
extern "C" {
#endif

/* one axis of one control (the directional buttons' left and right, say); zeroed: nothing held */
typedef struct {
    int direction;   /* held last frame: 1, -1 or 0 */
    int held_frames; /* how long, wound back at each repeat */
} MenuSteps;

/* Once a menu frame with the direction held (1, -1, or 0 for none): the step to take, 1, -1 or 0. */
int port_menu_steps_frame(MenuSteps *steps, int direction);

/* The direction a stick's axis (0 to 255, 128 at rest) is pushed in: 1, -1 or 0. It counts from half way out, as in
   the game, and until the stick is well back from there, so one push that wavers at the edge is one step.
   previous: the direction last frame. */
int port_menu_stick_direction(int previous, int axis);

#ifdef __cplusplus
}
#endif

#endif
