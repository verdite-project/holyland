/* A save with things of mods that are not on, or of a newer Holyland: asked, before it is loaded, whether to load it
   without them (port/overlay/load_question.cpp, a pop-up of the system's as the update's offer is). What the save has
   of them stays in it either way (port/include/port/mod_save.h). Where nobody can be asked (no window, a pad script)
   it is loaded, and the log says so.

   The game's thread, once a frame until the answer is there: the game goes on while the pop-up is open. */
#ifndef PORT_LOAD_QUESTION_H
#define PORT_LOAD_QUESTION_H

#include "port/mod_save.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PORT_LOAD_NOT_ASKED,
    PORT_LOAD_WAITING,
    PORT_LOAD_ANYWAY,
    PORT_LOAD_BACK,
} PortLoadAnswer;

/* Asks about the section last offered; one question at a time */
void port_load_question_ask(PortModSectionState state);
/* The answer so far; ANYWAY and BACK are given once, then it is NOT_ASKED again */
PortLoadAnswer port_load_question_answer(void);

#ifdef __cplusplus
}
#endif

#endif
