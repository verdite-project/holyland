/* port/include/port/load_question.h in a build with no window (no SDL3): there is nobody to ask */
#include <stdio.h>

#include "port/load_question.h"

static PortLoadAnswer answer;

void port_load_question_ask(PortModSectionState state) {
    (void)state;
    fprintf(stderr, "[saves] loaded without the mods' things: %s\n", port_mod_section_missing());
    answer = PORT_LOAD_ANYWAY;
}

PortLoadAnswer port_load_question_answer(void) {
    PortLoadAnswer now = answer;

    answer = PORT_LOAD_NOT_ASKED;
    return now;
}
