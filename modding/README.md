# Modding Holyland

- `include/holyland_mod.h`: the API a mod's plugin is built against.
- `game_interface.txt`: the game interface ID plugins are built against.
- `holyland_mod.cmake`: `holyland_add_mod`, to build plugins with Holyland (`-DKF4_MODS_SRC=<folder of mods>`).
- `examples/errand`: a mod with a script (docs/port/MOD_SCRIPTS.md): talks, choices, a count on the screen, a reward.
- `examples/whole_game`: a game of its own without code: a title, three maps, a quest and an end (docs/port/MODS.md).
- `examples/light_feet`: a key to leap and one to dash, without code (docs/port/MOD_STORIES.md, `push`).
- `examples/strange_lights`: effects of a mod's own: a blue fire ball, a falling star and the souls of the slain (docs/port/MOD_SCRIPTS.md).
- `examples/living_gear`: equipment that does things while it is worn: boots, a ring and a sword (docs/port/MOD_SCRIPTS.md).
- `examples/ferry`: an object moved by its script: a raft that carries the player over lava (docs/port/MOD_SCRIPTS.md).
- `examples/restless`: enemies brought into play by a script: what you kill rises once more behind you (docs/port/MOD_SCRIPTS.md).
- `examples/own_screens`: a HUD of a mod's own in place of the game's, a page to read and a menu (docs/port/MOD_SCRIPTS.md).
- `examples/hello`: a small mod with code: a setting, a key, events and a hook on a game function.

The guide: [docs/port/MODDING.md](../docs/port/MODDING.md).
