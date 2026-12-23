/* verdot_talk.h: PC-only. A mod's words in the game's own message box (ui/message.c), typed out page by page, with choices on the last page:
   up and down move between them, the use button takes one, Circle closes it with none. The world is held still meanwhile, as while
   an item is picked up. One at a time; the scripts keep the others waiting (scripts_main.gd). The game's thread. */
#ifndef KF_VERDOT_TALK_H
#define KF_VERDOT_TALK_H

#include "port/verdot.h"

#define VERDOT_TALK_CHOICES 16 /* the most */

extern const PortVerdotFunction verdot_talk_functions[];

/* Each game frame, before the scripts are told of it: the choices, and the answer told (PORT_VERDOT_TALK_ANSWERED). 1 while a talk has the
   box: the game is held */
int VerdotTalk_Frame(void);

#endif
