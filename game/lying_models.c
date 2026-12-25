/* lying_models.c: PC-only (game/content.h). A map has the models of the kinds of item that lie in it. One that has none
   of a mod's item (a script of a mod's put it there, or a save has it) gets it here, read when it is first needed. */
#include <stdlib.h>
#include <string.h>

#include "item/item.h"
#include "player/player.h"
#include "port/content.h"
#include "port/platform.h"
#include "content.h"

#define KINDS_MOST 32            /* as many as a map of the game's has */
#define ROOM_BYTES (1024 * 1024) /* a map slot's */

void *MapItem_FindModelSource(int slot, int kind);
extern LevelDef item_name_defs[ITEM_ROOM];

typedef struct {
    s32 count;
    s32 used;                    /* bytes */
    s16 kinds[KINDS_MOST];
    ItemModelSource sources[KINDS_MOST];
} Brought;

static Brought brought[2];
static char brought_data[2][ROOM_BYTES] __attribute__((aligned(16)));

static ItemModelSource *bring(Brought *slot, char *data, s32 kind) {
    ItemModelSource *source = &slot->sources[slot->count];
    size_t size = 0;
    unsigned char *file = port_content_lying_model(kind, &size);

    if (file == NULL) {
        port_event("items: there is no model of kind %d to lie in a map", kind);
        return NULL;
    }
    if (size > (size_t)(ROOM_BYTES - slot->used)) {
        port_event("items: no room for the model of kind %d (%zu bytes)", kind, size);
        free(file);
        return NULL;
    }
    data += slot->used;
    memcpy(data, file, size);
    free(file);
    source->model_data = data;
    source->texture = data + *(s32 *)data; /* (a model's first word is its size) */
    slot->used += ((s32)size + 15) & ~15;
    slot->kinds[slot->count++] = (s16)kind;
    return source;
}

ItemModelSource *Content_LyingModel(int slot, s32 item) {
    s32 kind = (s32)item_name_defs[item].file_number, i;
    ItemModelSource *source = MapItem_FindModelSource(slot, kind);

    if (source != NULL || (item < ITEM_COUNT && kind < PORT_CONTENT_FIRST_MODEL)) {
        return source; /* (one of the game's items is in no map without its model, as it always was) */
    }
    for (i = 0; i < brought[slot].count; i++) {
        if (brought[slot].kinds[i] == kind) {
            return &brought[slot].sources[i];
        }
    }
    return brought[slot].count < KINDS_MOST ? bring(&brought[slot], brought_data[slot], kind) : NULL;
}

void Content_ForgetLyingModels(int slot) {
    memset(&brought[slot], 0, sizeof(brought[slot]));
}
