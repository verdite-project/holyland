/* mod_title.h: PC-only. What is seen and heard before the game begins as a mod has it: its title.json (docs/port/MODS.md, "The
   title"; port/verdot/mod_title.cpp). Read once, on the main thread, before the game runs; the game's thread afterwards. */
#ifndef PORT_MOD_TITLE_H
#define PORT_MOD_TITLE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int has_picture;   /* the disc's three pieces of the picture are the mod's: drawn as bright as they are, without the game's logo */
    int skips_logos;   /* the logos before the title */
    int skips_opening; /* the movie after New Game */
    int skips_ending;  /* the movie at the end */
} PortModTitle;

/* Reads the title.json of the last mod that has one, and gives the disc the mod's picture. After port_mods_open */
void port_mod_title_open(void);

/* Never NULL */
const PortModTitle *port_title_of_mod(void);

/* What the title's picture is drawn with: the game shows its own at a quarter of its brightness, a mod's is as bright as its file */
float port_title_picture_scale(void);

/* (port/verdot/mod_sounds.cpp) The title is shown: 1 when a mod's music plays, 0: the disc's is wanted. And it is shown no more */
int port_mod_title_music_begin(void);
void port_mod_title_music_end(void);

#ifdef __cplusplus
}
#endif

#endif
