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
     OWN_WORD("Deep in a faded forest lies that land.")},
    {18.8, 24.6, OWN_WORD("Hidden within this land is an ancient city, once known to the forest folk as the Holy Land."),
     OWN_WORD("The ancient city, a place the forest folk once called the Holy Land.")},
    {27.2, 33.4, OWN_WORD("Buried in the depths of the city, a warning was discovered long after the rulers had fallen."),
     OWN_WORD("Its rulers perished, and deep in the ruined city certain words remain.")},
    {37.2, 43.4, OWN_WORD("Grave misfortune will befall those who behold the idol that stares into the darkness."),
     OWN_WORD("\"The Idol of Sorrow, gazing into the darkness, brings calamity to all who take it in hand.\"")},
    {44.9, 50.6, OWN_WORD("The idol, taken from the ancient land, led the kingdom down a path of destruction."),
     OWN_WORD("The idol, brought out of the ancient land, had led the kingdom to the brink of ruin.")},
    {52.7, 55.4, OWN_WORD("The idol must be returned."),
     OWN_WORD("The idol must be returned to its rightful place.")},
    {56.1, 61.6, OWN_WORD("Under a dark and cloudy sky, the Swordmaster led his men to the ancient land."),
     OWN_WORD("Under a sky of dark clouds, the Swordmaster set out for that land with his men.")},
    {62.5, 68.0, OWN_WORD("The cursed land swallowed the soldiers, and all that remained was dark silence."),
     OWN_WORD("The land of calamity swallowed them, and afterward only silence remained.")},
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
