/* The opening's narration (port/include/port/opening_subtitles.h). The times were measured on the discs' sound: the two
   voices are what differs between the North American and the Japanese opening, and they start and end each line
   together. */
#include "port/opening_subtitles.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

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

enum { LINES = sizeof(narration) / sizeof(narration[0]) };

static const double LINE_FADE_SECONDS = 0.25;
static const double SHADE_FADE_SECONDS = 0.6;

/* 0 to 1 over `fade` seconds from `from`, and back to 0 at `until` */
static float faded(double seconds, double from, double until, double fade) {
    double edge = seconds - from < until - seconds ? seconds - from : until - seconds;

    if (edge <= 0) {
        return 0.0f;
    }
    return edge < fade ? (float)(edge / fade) : 1.0f;
}

OpeningSubtitle opening_subtitle_at(DiscLanguage voice, double seconds) {
    OpeningSubtitle now = {NULL, 0.0f, 0.0f};

    if (voice != DISC_LANGUAGE_ENGLISH && voice != DISC_LANGUAGE_JAPANESE) {
        return now;
    }
    now.shade = faded(seconds, narration[0].from - SHADE_FADE_SECONDS, narration[LINES - 1].until + SHADE_FADE_SECONDS,
                      SHADE_FADE_SECONDS);
    for (int i = 0; i < LINES; i++) {
        const NarrationLine *line = &narration[i];

        if (seconds >= line->from && seconds < line->until) {
            now.text = voice == DISC_LANGUAGE_ENGLISH ? line->english : line->japanese;
            now.text_opacity = faded(seconds, line->from, line->until, LINE_FADE_SECONDS);
        }
    }
    return now;
}

/* the characters of UTF-8 text's first `bytes` bytes */
static int characters(const char *text, size_t bytes) {
    int count = 0;

    for (size_t i = 0; i < bytes; i++) {
        count += ((unsigned char)text[i] & 0xC0) != 0x80;
    }
    return count;
}

size_t opening_subtitle_break(const char *text) {
    enum { ROW_CHARACTERS = 64, PUNCTUATION_WORTH = 16 }; /* (a pause may be that far from the middle) */
    int total = characters(text, strlen(text));
    int best_cost = total;
    size_t best = 0;

    if (total <= ROW_CHARACTERS) {
        return 0;
    }
    for (size_t i = 1; text[i] != 0; i++) {
        int cost;

        if (text[i] != ' ') {
            continue;
        }
        cost = abs(2 * characters(text, i) - total) / 2;
        if (strchr(",.;:", text[i - 1]) != NULL) {
            cost -= PUNCTUATION_WORTH;
        }
        if (cost < best_cost) {
            best_cost = cost;
            best = i;
        }
    }
    return best;
}
