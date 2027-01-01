/* reach_rules.c: PC-only. See reach_rules.h. */
#include <math.h>
#include <string.h>

#include "reach_rules.h"
#include "script/script.h"

#define COS_TO_THE_SIDE 0.70710678f /* 45 degrees */
#define AT_THE_FEET 60.0f           /* this near to the side no longer says much */
#define MOST_VIEW_UP 0.34202014f    /* the sine of 20 degrees */
#define MOST_UP_OR_DOWN_RAD 1.04719755f

/* Whether the way to it, seen from above, is within the angle of the view's */
static int within_side(const float to[3], const float view[3]) {
    float length = sqrtf(to[0] * to[0] + to[2] * to[2]) * sqrtf(view[0] * view[0] + view[2] * view[2]);

    return to[0] * view[0] + to[2] * view[2] >= length * COS_TO_THE_SIDE;
}

static float pitch_rad(const float way[3]) {
    return atan2f(way[1], sqrtf(way[0] * way[0] + way[2] * way[2]));
}

int reach_item_in_front(const float to_item[3], const float view[3]) {
    if (-view[1] > MOST_VIEW_UP) {
        return 0;
    }
    return to_item[0] * to_item[0] + to_item[2] * to_item[2] <= AT_THE_FEET * AT_THE_FEET || within_side(to_item, view);
}

int reach_thing_in_front(const float to_thing[3], const float view[3]) {
    return within_side(to_thing, view) && fabsf(pitch_rad(to_thing) - pitch_rad(view)) <= MOST_UP_OR_DOWN_RAD;
}

float reach_centredness(const float to_thing[3], const float view[3]) {
    float length = sqrtf(to_thing[0] * to_thing[0] + to_thing[1] * to_thing[1] + to_thing[2] * to_thing[2]);

    if (length <= 0.0f) {
        return 1.0f;
    }
    return (to_thing[0] * view[0] + to_thing[1] * view[1] + to_thing[2] * view[2]) / length;
}

/* How many words an instruction's operands take (Script_SkipWord, script/script.c) */
static int operand_words(uint32_t word) {
    int operand = (int)(word & 0xFFFF);

    switch (word >> 16) {
    case SCRIPT_WORD_LABEL:
    case SCRIPT_WORD_END:
    case SCRIPT_WORD_BEGIN_NO_WAIT:
    case SCRIPT_WORD_END_NO_WAIT:
    case SCRIPT_WORD_JUMP:
        return 0;
    case SCRIPT_WORD_IF:
        return (operand >> 8) * 5 + 1;
    case SCRIPT_WORD_SET:
        return operand;
    case SCRIPT_WORD_HALT:
        return operand + 1;
    default:
        return operand * 2;
    }
}

int reach_script_asks_for(const uint32_t *script, int label, int item) {
    /* an "if"'s condition: the word at 0x20 of variable block 1 (GameStatus.item_to_use), is, the number */
    const uint32_t asked[5] = {0x40001, 0x20, 0, 0x40000, (uint32_t)item};
    int inside = 0;

    while (script != NULL) {
        uint32_t word = *script++;
        int words = operand_words(word);

        if ((word >> 16) == SCRIPT_WORD_LABEL) {
            if (inside || (word & 0xFFFF) == SCRIPT_LABEL_END) {
                return 0;
            }
            inside = (int)(word & 0xFFFF) == label;
        }
        if (inside && (word >> 16) == SCRIPT_WORD_IF) {
            for (int i = 1; i + 5 <= words; i += 5) { /* (the first word is where it goes when not so) */
                if (memcmp(&script[i], asked, sizeof(asked)) == 0) {
                    return 1;
                }
            }
        }
        script += words;
    }
    return 0;
}
