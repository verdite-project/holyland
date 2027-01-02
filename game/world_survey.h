/* world_survey.h: PC-only, developers' builds. Where the player can walk: KF4_WORLD_SURVEY=FILE floods the map the game
   is on (--teleport MAP) with the game's own collision, writes what it found to FILE and ends the program.
   tools/randomizer/survey.py runs it over every map and reads the files.

   The file is lines of text, positions in the map's own coordinates:
     M map objects records
     N node x y z record origin water effect kills [object...]   somewhere the player can stand; origin is the
                                 MapSlot.origins entry its record leads by (255 none); the objects are those the player
                                 is inside of there, which must be open, broken or moved away
     E from to speed             a step (100 units, or a fall) from one to the other; speed is how fast it landed
     V from                      a step from it falls out of the map
     T kind index node           the player at node can reach the thing: kind I fixed item, O object, S creature
     L object end node           the player at node can take the ladder from its end 0 or 1; P object end node: where
                                 the ladder's end puts him */
#ifndef WORLD_SURVEY_H
#define WORLD_SURVEY_H

/* (each vblank, the game's thread) does the survey once the player stands on the map asked for */
void WorldSurvey_Vblank(void);

#endif
