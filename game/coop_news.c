/* PC-only: see coop_news.h. */
#include "coop_news.h"

#include <stdio.h>

#include "common.h"
#include "port/automap.h"
#include "port/coop.h"
#include "port/own_text.h"
#include "port/platform.h"
#include "port/player_ui.h"

#define WAITING_MOST 8      /* (older ones are dropped: a whole pack sold would be read for a minute) */
#define SHOWN_MS 4000
#define SHOWN_FRAMES 75     /* before the next takes its place */

static struct {
    PortCoopNews lines[WAITING_MOST];
    int count, frames_left;
} waiting;

void CoopNews_Forget(void) {
    waiting.count = waiting.frames_left = 0;
}

static void listen(void) {
    PortCoopNews news;
    int i;

    while (port_coop_next_news(&news)) {
        if (waiting.count == WAITING_MOST) {
            for (i = 1; i < WAITING_MOST; i++) {
                waiting.lines[i - 1] = waiting.lines[i];
            }
            waiting.count--;
        }
        waiting.lines[waiting.count++] = news;
    }
}

static void show(const PortCoopNews *news) {
    static const char *const words[PORT_COOP_NEWS_COUNT] = {
        [PORT_COOP_FOUND] = OWN_WORD("%s found %s"), [PORT_COOP_BOUGHT] = OWN_WORD("%s bought %s"), [PORT_COOP_SOLD] = OWN_WORD("%s sold %s")};
    char item[96], things[112], text[220];

    if (news->item == 0) {
        snprintf(text, sizeof(text), port_own_text(OWN_WORD("%s found %d gold")), news->name, news->gold);
    } else {
        Automap_ItemName(news->item, item, sizeof(item));
        if (news->count > 1) {
            snprintf(things, sizeof(things), "%s x%d", item, news->count);
        } else {
            snprintf(things, sizeof(things), "%s", item);
        }
        snprintf(text, sizeof(text), port_own_text(words[news->what]), news->name, things);
    }
    port_player_ui_notice(text, SHOWN_MS);
    port_event("co-op news: %s", text);
}

void CoopNews_Update(void) {
    int i;

    listen();
    if (waiting.frames_left > 0) {
        waiting.frames_left--;
        return;
    }
    if (waiting.count == 0) {
        return;
    }
    show(&waiting.lines[0]);
    waiting.frames_left = SHOWN_FRAMES;
    for (i = 1; i < waiting.count; i++) {
        waiting.lines[i - 1] = waiting.lines[i];
    }
    waiting.count--;
}
