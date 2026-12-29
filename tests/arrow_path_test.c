/* arrow_path_test.c: the flight of the bow's reticle (game/arrow_path.h) */
#include <math.h>
#include <stdio.h>

#include "arrow_path.h"

static int failures;

static void near(const char *what, float got, float want) {
    if (!(fabsf(got - want) < 1e-3f)) {
        printf("%s: %g, not %g\n", what, got, want);
        failures++;
    }
}

int main(void) {
    static const float base[3] = {0, 0, 100};
    static const float eye[3] = {0, -50, 0}, far_end[3] = {0, -50, 200}, high[3] = {0, -500, 200};
    static const float wide[3] = {60, -50, 0}, wide_end[3] = {60, -50, 200}, above[3] = {0, -300, 100};
    static const float under[3] = {0, 100, 100}, inside[3] = {0, -50, 100}, short_end[3] = {0, -50, 50};
    /* a camera at 0 looking along z: x' = 2048 + 512 x / z */
    static const float screen[16] = {512, 0, 0, 0, 0, 512, 0, 0, 2048, 2048, 0, 1, 0, 0, 0, 0};
    static const float ahead[3] = {100, -50, 200}, behind[3] = {0, 0, -1};
    ArrowPath path = {{0, 0, 0}, {0, 0, 10}, 2, 1, 0};
    ArrowPath steps = path;
    float x = 0, y = 0;

    /* frames 0 and 1 fly straight; frames 2 and 3 fall by 2, then 4 */
    arrow_path_fly(&path, 2);
    near("straight", path.position[1], 0);
    arrow_path_fly(&path, 2);
    near("fallen", path.position[1], 6);
    near("on", path.position[2], 40);
    for (int i = 0; i < 4; i++) {
        arrow_path_fly(&steps, 1);
    }
    near("in steps", steps.position[1], path.position[1]);

    near("hit", arrow_path_meets_cylinder(eye, far_end, base, 50, 100), 0.25f);
    near("beside", arrow_path_meets_cylinder(wide, wide_end, base, 50, 100), -1);
    near("over", arrow_path_meets_cylinder(high, above, base, 50, 100), -1);
    near("too short", arrow_path_meets_cylinder(eye, short_end, base, 49, 100), -1);
    near("from inside", arrow_path_meets_cylinder(inside, far_end, base, 50, 100), 0);
    near("down onto it", arrow_path_meets_cylinder(above, under, base, 50, 100), 0.5f);

    if (!arrow_path_on_screen(screen, ahead, &x, &y)) {
        printf("ahead is not on the screen\n");
        failures++;
    }
    near("screen x", x, 2304);
    near("screen y", y, 1920);
    if (arrow_path_on_screen(screen, behind, &x, &y)) {
        printf("behind is on the screen\n");
        failures++;
    }
    printf("%d failures\n", failures);
    return failures != 0;
}
