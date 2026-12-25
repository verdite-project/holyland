/* The mods' content.json files read and put into the game's tables, by port/platform/mods.c at start, before the game
   runs; port/content.h has the format, and the answers afterwards. Main thread. */
#ifndef PORT_CONTENT_OPEN_H
#define PORT_CONTENT_OPEN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The archive and the texts of the game it is put into, and the mods' folders */
typedef struct {
    unsigned char *(*read_member)(const char *name, uint32_t *size); /* malloc'd, NULL: not there */
    int (*replace_member)(const char *name, const void *data, uint32_t size);
    int (*add_message)(const char *text);                            /* the number it gets, 0: no room */
    void (*write_name)(const char *name, unsigned char *to, size_t room);
    int (*add_member)(const char *name, const void *data, uint32_t size);
    unsigned char *(*read_mod_file)(const char *mod, const char *path, size_t *size); /* malloc'd, NULL: not there */
    /* two mods change one field of the game's item ("item 6's hp_heal"): the later one's is used */
    void (*overlap)(const char *earlier_mod, const char *later_mod, const char *what);
} ContentGame;

/* One mod's file, the mods in their order; 0: left out, the log says why */
int content_add(const char *mod, const char *json, size_t size);

/* Once all are in. How many things were left out (the log says which, and why). */
int content_build(const ContentGame *game);

#ifdef __cplusplus
}
#endif

#endif
