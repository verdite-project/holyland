/* screen_pictures.h: PC-only. Pictures the mods keep on the screen during play (port/verdot/screen_pictures.cpp): a HUD of a mod's own, a
   map, a page. The game's thread. game/verdot_picture.c draws them. */
#ifndef PORT_SCREEN_PICTURES_H
#define PORT_SCREEN_PICTURES_H

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_SCREEN_PICTURE_WHOLE 1000

typedef struct {
    int across, down; /* thousandths of the 4:3 screen: its left edge is at the left at 0, its right edge at the right at 1000 */
    int height;       /* thousandths of the screen's */
    int part;         /* thousandths of its width, from the left, that are shown */
} PortPicturePlace;

/* One of them on a screen of so many pixels */
typedef struct {
    const unsigned char *rgba; /* width x height, rows from the top; good until the next call of any of these */
    int width, height;
    int left, top;             /* may be outside the screen */
    int part;                  /* so many of its columns are shown */
} PortPlacedPicture;

/* The mod's picture of that name, new or in place of the one before. `file`: a PNG in the mod's folder. NULL, or why it cannot be */
const char *port_screen_picture_set(const char *mod, const char *name, const char *file, const PortPicturePlace *place);
void port_screen_picture_remove(const char *mod, const char *name);
/* Another game was begun or loaded: no pictures, and the game's HUD again */
void port_screen_pictures_clear(void);

/* How many there are; number `at` of them, the lowest first, on a screen of width x height pixels that fills 4:3: 0 when nothing of it is seen */
int port_screen_pictures_count(void);
int port_screen_picture_placed(int at, int width, int height, PortPlacedPicture *out);

/* The game's own HUD */
void port_hud_show(int shown);
int port_hud_is_shown(void);

#ifdef __cplusplus
}
#endif

#endif
