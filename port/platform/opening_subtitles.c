/* The opening's narration (port/include/port/opening_subtitles.h). The times were measured on the discs' sound: the two
   voices are what differs between the North American and the Japanese opening, and they start and end each line
   together. */
#include "port/opening_subtitles.h"

#include <stddef.h>

#include "port/own_text.h"

typedef struct {
    double from, until; /* seconds into the movie */
    const char *english; /* as the English narrator says it */
    const char *japanese; /* what the Japanese narrator says, in English */
} NarrationLine;

static const NarrationLine narration[] = {
    {14.5, 18.5, OWN_WORD("The cursed land lies deep in a dense, colorless forest."),
     OWN_WORD("Deep within a faded forest, there lies a land.")},
    {18.8, 24.6, OWN_WORD("Hidden within this land is an ancient city, once known to the forest folk as the Holy Land."),
     OWN_WORD("An ancient city, once called the Holy Land by the forest folk.")},
    {27.2, 33.4, OWN_WORD("Buried in the depths of the city, a warning was discovered long after the rulers had fallen."),
     OWN_WORD("Its rulers are gone, but deep within the ruins, these words remain:")},
    {37.2, 43.4, OWN_WORD("Grave misfortune will befall those who behold the idol that stares into the darkness."),
     OWN_WORD("\"The Idol of Sorrow stares into the darkness. Calamity befalls all who lay hands upon it.\"")},
    {44.9, 50.6, OWN_WORD("The idol, taken from the ancient land, led the kingdom down a path of destruction."),
     OWN_WORD("Taken from the ancient land, the idol had brought the kingdom to the brink of ruin.")},
    {52.7, 55.4, OWN_WORD("The idol must be returned."),
     OWN_WORD("The idol must be returned to where it belongs.")},
    {56.1, 61.6, OWN_WORD("Under a dark and cloudy sky, the Swordmaster led his men to the ancient land."),
     OWN_WORD("Beneath a sky of dark clouds, the Swordmaster led his men to that land.")},
    {62.5, 68.0, OWN_WORD("The cursed land swallowed the soldiers, and all that remained was dark silence."),
     OWN_WORD("The land of calamity swallowed them, and in their wake, only silence remained.")},
};

const char *opening_subtitle_at(DiscLanguage voice, double seconds) {
    for (size_t i = 0; i < sizeof(narration) / sizeof(narration[0]); i++) {
        const NarrationLine *line = &narration[i];

        if (seconds < line->from || seconds >= line->until) {
            continue;
        }
        if (voice == DISC_LANGUAGE_ENGLISH) {
            return line->english;
        }
        return voice == DISC_LANGUAGE_JAPANESE ? line->japanese : NULL;
    }
    return NULL;
}
