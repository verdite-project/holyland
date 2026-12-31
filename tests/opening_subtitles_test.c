/* The opening movie's subtitles (port/include/port/opening_subtitles.h): both voices' lines at their times, none
   between them, in order and long enough to read. */
#include <stdio.h>
#include <string.h>

#include "port/opening_subtitles.h"

static int failures;

static void check(const char *name, int ok) {
    printf("%s: %s\n", ok ? "ok" : "FAILED", name);
    failures += !ok;
}

/* the lines of a voice over the movie's 92.4 seconds, and the least a second of one has to be read in letters */
static int count_lines(DiscLanguage voice, double *most_letters_a_second) {
    const char *last = NULL;
    double from = 0;
    int lines = 0;

    *most_letters_a_second = 0;
    for (int tenth = 0; tenth <= 924; tenth++) {
        const char *line = opening_subtitle_at(voice, tenth / 10.0);

        if (line == last) {
            continue;
        }
        if (last != NULL) {
            double rate = (double)strlen(last) / (tenth / 10.0 - from);

            *most_letters_a_second = rate > *most_letters_a_second ? rate : *most_letters_a_second;
        }
        lines += line != NULL;
        from = tenth / 10.0;
        last = line;
    }
    return last == NULL ? lines : -1; /* (the last line ends before the movie) */
}

int main(void) {
    double rate;
    const char *english = opening_subtitle_at(DISC_LANGUAGE_ENGLISH, 53.0);
    const char *japanese = opening_subtitle_at(DISC_LANGUAGE_JAPANESE, 53.0);

    check("eight English lines", count_lines(DISC_LANGUAGE_ENGLISH, &rate) == 8);
    check("the English ones can be read", rate < 21);
    check("eight Japanese lines", count_lines(DISC_LANGUAGE_JAPANESE, &rate) == 8);
    check("the Japanese ones can be read", rate < 21);
    check("each voice its own words", english != NULL && japanese != NULL && strcmp(english, japanese) != 0);
    check("nothing before the narration", opening_subtitle_at(DISC_LANGUAGE_ENGLISH, 0.0) == NULL);
    check("nothing between lines", opening_subtitle_at(DISC_LANGUAGE_ENGLISH, 35.0) == NULL);
    check("nothing while no movie plays (-1)", opening_subtitle_at(DISC_LANGUAGE_JAPANESE, -1.0) == NULL);
    check("nothing for a voice there is none of", opening_subtitle_at(DISC_LANGUAGE_FRENCH, 53.0) == NULL);
    return failures ? 1 : 0;
}
