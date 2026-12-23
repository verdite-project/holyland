# Mods' scripts

A mod's scripts are GDScript, run by Godot's own engine (`libverdot`, beside the program), which is loaded only when a mod
that is on has a script. [Verdot](https://github.com/verdite-project/verdot) makes them; any text editor does too. Each extends one of
the classes in `verdot/addons/verdot/holyland/api`, whose comments say what each function does:

| Given to | Where | Extends |
| --- | --- | --- |
| the whole mod | `script` in `mod.json` | `HolylandModBehavior` |
| an item | its `behaviour` | `HolylandItemBehavior`, or `HolylandWeaponBehavior`, `HolylandWornBehavior` |
| one of the player's magics | its `behaviour` | `HolylandMagicBehavior` |
| a kind of creature | its `behaviour` | `HolylandCreatureBehavior` |
| an object of a map | its `behaviour` | `HolylandObjectBehavior` |

`game`, `player` and `save` are there in all of them; `save` is the mod's own dictionary, kept in the player's saves.
[`modding/examples/errand`](../../modding/examples/errand) is a whole mod in one script: the old man of the Village Ruins asks for
monsters to be killed, counts them and pays.

## Told, and asked

Most functions a script has are told what happened: `on_enemy_killed`, `on_item_picked_up`, `on_map_entered`. Some are asked first, and
what they change is what the game does:

| Function | What it may change |
| --- | --- |
| `on_enemy_hurting`, `on_player_hurting`, a creature's `on_hurting` | `hit.damage`; 0 is no blow |
| `on_magic_casting`, a magic's `on_casting` | `cast.cost`, the MP; `cast.refused` |
| `on_item_using`, an item's `on_using` | `use.used_up`; `use.refused` |
| `on_enemy_used`, a creature's `on_used` | `talk.game_talks`: whether the game's own words are said |
| `on_object_used`, an object's `game_uses` | whether the game does what the object does: a door may stay shut |

Every mod that is on is asked, in the mods' order, each given what the one before it left. An answer has to be there when the function
returns: what it does after an `await` comes too late. What a script does itself (`enemy.hurt`, `player.use`) does not ask or tell the
script that is running.

## Talking

```gdscript
func on_enemy_used(talk: HolylandTalk) -> void:
	talk.game_talks = false
	if await game.choose("Will you go on?", ["Yes", "No"]) == 0:
		await game.say("Then go.")
```

- The words are in the game's message box, broken into lines and pages there; `\n` is a new line. The world holds still meanwhile, and
  so do `on_frame` and `game.wait`.
- `choose` gives the choice's place from 0, or -1 when it was closed with Circle or the game was loaded. Up to four choices are seen
  at once, the others by going down.
- `show_text("count", "3 left", Vector2(0.5, 0.05))` keeps a line on the picture during play, "" takes it away. They are gone when a
  game is begun or loaded: show them again in `on_loaded`.
- The letters are those of the game's font.

## The game's story and places

- `story_flag`, `story_value` and `map_flag` are the game's own (what has been done, which door was opened), and are kept in the
  player's saves: what a mod sets there stays when it is turned off. A mod's own progress goes in `save`.
- `game.warp(map, place, heading)` and `game.enter(map)` take the player to a map; `run_script` starts one of the map's own
  scripts; `open_trade`, `open_smith` and `open_save` open the game's menus.
  `play_ending` ends the game as its own end does, `return_to_title` without the ending ([MODS.md](MODS.md), The title).
- Places are metres, `y` up, as in Verdot's maps; headings are degrees, 0 to -Z.

## Effects of a mod's own

What a magic looks like and how it flies is an effect. `content.json` has a mod's own ("effects"; in Verdot, New Effect on the Items tab),
each like one of the game's with another colour, size, look or speed; all it sets off (a fire ball's ball, tail and burst) is its own too:

```json
"effects": {"cold_fire": {"like": 14, "tint": "#2060ff", "size": 160, "parts": {"1": {"speed": 14}}}},
"magic": {"cold_fire": {"like": 1, "name": "Cold Fire", "effect": "cold_fire"}}
```

- The `effect` of a magic names it; `port/include/port/content.h` has the format, `port/content/param_fields.cpp` the fields.
- `game.show_effect("my-mod/soul", place, direction)` shows one anywhere, or one of the game's by number. It hurts nobody.
- A part is changed by the game's number of it. The fire ball (14) sets off 1, the ball; 17, its sparks; and 5, its burst.
- `modding/examples/strange_lights` has a blue fire ball, a star that falls and bursts, and the souls of the slain.

## Magic the player learns

`player.teach("my-mod/ember")`, or the step `teach` in a story, has the player know a mod's magic. It is then in the game's own Magic page or
at the left hand on the Equipment page, with its `name` and `text` from `content.json` and the picture, sounds and school of the spell it is
like; the magic button casts it. It has one level. `player.forget` takes it away, `hold_magic` puts it in hand, `magic_level` says whether
it is known. Saves keep it by name (`port/include/port/mod_save.h`). It cannot be on the shortcut button.

## What the player wears, and what ails them

```gdscript
extends HolylandWornBehavior # the "behaviour" of a worn item in content.json; a weapon's is a HolylandWeaponBehavior

func on_put_on() -> void:
	player.pace = 1.5

func on_taken_off() -> void:
	player.pace = 1.0
```

- `on_put_on` is told again after a load, after `on_loaded`. `is_worn` says how it is, for an `on_frame` that does something all the
  while. What is on and off again within one frame is not told. A mod's own script hears of every item in `on_equipped(slot, item, before)`;
  the weapon in hand is `Slot.WEAPON`.
- `player.equip(item)`, as before, `player.take_off(item)` and `player.is_wearing(item)`.
- `player.afflict(HolylandPlayer.Ailment.CURSE, 20.0)`, `cure`, `ailment` (1 or 0) and `ailment_seconds`. The game shows, counts and heals them as
  its own; an amulet or ring that protects from one does not keep a script's off.
- `modding/examples/living_gear` has boots that hurry, a ring that shakes ailments off, and a sword that will not be put away.

## Enemies that are called in

```gdscript
func on_key_pressed(_key: String) -> void:
	game.spawn(12, player.position + player.forward() * 4.0)   # enemy 12 of the map, alive again, four metres ahead
```

- `spawn(number, at)` brings an enemy of the map's own list, one that waits or one that died: the number is the one Verdot's map gives it.
  Without `at` it comes where it belongs, or where it was last brought. `on_enemy_appeared` tells when it has come.
- It is `false` when the map has no such number, or that enemy is in play. So as many come at once as the map has: place some for it, with
  "When a script starts it" for "Start".
- One killed after it was brought counts as killed in the save, as ever. Where it was brought to is not in a save.
- `modding/examples/restless` has what the player kills rise once more behind them. `game/verdot_spawn.c` has it.

## Objects that move

```gdscript
var gate := game.object(12)                                  # by its number in the map, as Verdot's map gives it
await gate.move_to(gate.position + Vector3.UP * 3.0, 2.0)    # up in two seconds
gate.shown = false                                           # and gone
```

- An object's `position`, `rotation_degrees` and `scale` may be set: its picture and what is in the player's way go with it. `move_to(place,
  seconds, turned)` does it in time, and its signal comes when it is there. Who stands on it is carried and turned with it, as on the game's lifts.
- A wall stops who is carried, not the object. Nothing stops an object: it goes through walls.
- `shown` says whether it is there at all, `tint(colour)` colours it, `shatter()` breaks a kind that can break.
- `play(motion, over_and_over)` begins one of the eight motions its kind may have (a door's opening, a chest's lid). The object then does
  nothing by itself until `let_go()`.
- What is shown and what is open is in a save, as ever. A place, turn, size and colour are not, and are as the map has them when it is entered
  again: set them in `on_map_entered`.
- `modding/examples/ferry` is a raft over lava. `game/verdot_object.c` has it.

## How the player moves

```gdscript
func on_loaded() -> void:
	player.pace = 1.3                                      # a third faster than the game has it; 0 to 4

func on_key_pressed(key: String) -> void:
	if key == "leap" and player.on_ground:
		player.push(player.forward() * 4.0 + Vector3.UP * 13.0) # metres a second
```

- `pace` is walking alone, not turning. It is not in a save: set it in `on_loaded`. Weight, water and ailments slow the player as ever.
- `push` takes the place of what is left of the last one. On the ground it wears off (9 metres a second end after 2 metres), in the air it
  does not. Up, 12 is a leap of 1.4 metres and 15 one of 2.1; who comes down from high enough is hurt, as in any fall. Up does nothing in water.
- Walls and roofs of the maps stop the player as ever. Doors and other objects do not stop a head from below, and a leap may bring the player
  over a low wall to where the map has no floor.
- `modding/examples/light_feet` has a leap and a dash without code. `game/verdot_move.c` has it.

## A mod's own HUD and pages

```gdscript
func on_loaded() -> void:
	game.show_hud(false)                                                     # the game's own is gone
	show_picture("frame", "ui/frame.png", Vector2(0.0, 1.0), 0.1)            # at the bottom left, a tenth of the screen high

func on_frame(_seconds: float) -> void:
	show_picture("hp", "ui/hp.png", Vector2(0.0, 1.0), 0.1, float(player.hp) / player.max_hp) # so much of it, from the left
```

A menu of the mod's own holds the game still while it asks for buttons:

```gdscript
show_picture("menu", "ui/menu.png")
var button := "up"
while button not in ["accept", "back", ""]:
	button = await game.next_button()                # "up", "down", "left", "right", "accept", "back"
hide_picture("menu")                                     # it asks no more: the game goes on
```

- A picture is a PNG file of the mod's, see-through where it is. It stays on the screen under its name until `hide_picture`, another picture of
  that name, or a load. The place is as `show_text`'s: 0 is the left or the top edge, 1 the right or the bottom one. Its height is a part
  of the screen's and its own shape gives the width. 64 at a time for all mods together; the first shown is the lowest, the texts are over all.
- They are drawn with the HUD, in the middle 4:3 of a wider picture. The game goes on under them.
- One larger than a quarter of the screen is drawn at half the resolution. When there is more than a frame can hold, the last are left out
  and the log says so.
- `show_hud(false)` hides the game's HUD, not what the player has turned on beside it (the hands' cross, the enemy's health bar, the map).
- `next_button` gives "" when the player is not in play or another menu asks: end the loop then. The pad's directions and the player's own
  walking buttons are its directions, cross and the button that uses things accept, circle and triangle go back.
- `modding/examples/own_screens` has bars, a page to read and a menu. `game/verdot_picture.c` and `game/verdot_button.c` have it.

## A film: the camera where a mod wants it

```gdscript
game.film(Vector3(-40.0, 3.5, 85.7), Vector3(-43.0, 1.5, 82.7))      # there at once, looking at the second place
game.film(Vector3(-46.0, 2.5, 85.7), Vector3(-43.0, 1.5, 82.7), 4.0) # and over to here in 4 seconds
await game.wait(4.0)
game.end_film()
```

The player stands where they are, unhurt and without the HUD, as in the game's own scenes; people, enemies and scripts go on. `say` and
`show_text` put words over it. It ends by itself when the player comes to another map, at a load, and a minute after its last shot. While a
scene of the game's own holds the player there is none (`film` gives false). `game/verdot_film.c` has it.

## Sounds and music of a mod's own

- `game.play_file("my-mod/sounds/bell.ogg")` plays a file of the mod's, by the mod and its place in the mod's folder: `.ogg` (Vorbis) or
  `.wav` (PCM of 8, 16 or 24 bits), one or two channels, any rate, up to 64 MB, 32 at once. `game.play_file_at(place, file, reach)` plays
  it from a place, louder the nearer the player is. Both give a `HolylandSound`, which can be moved, made quieter and stopped.
- `game.play_music("my-mod/music/hall.ogg", loudness, fade)` plays one over and over in place of the game's music, also in other maps,
  until `game.stop_music()` or a load. An `.ogg` with the comments `LOOPSTART` and `LOOPLENGTH`, in samples, has a beginning that is not
  repeated. With a number it is the disc's music, as before.
- The options' volumes are for these too. Without code, a story does the same: [MOD_STORIES.md](MOD_STORIES.md).

## When one goes wrong

The game waits while a script runs. One that runs for 2 seconds is stopped, and one with 5 errors is off until the next start; the log
has every error, with its line. A mod's code can do what any program can: turn on only mods from people you trust.

## How it works

`port/include/port/verdot.h` is the interface. `port/verdot/` runs Godot; `game/verdot_*.c` have the functions scripts call, a table a
file (`port_verdot_function_tables`), and `game/verdot_game.c` tells and asks what happens, from one line in each place of the game's
code it happens in. A new function is a row in a table and a function in the api; a new event is a number in `verdot.h`.

`third_party/verdot/sound/file_sounds.hpp` decodes and mixes the mods' own sounds, on the thread the sound is made on; `port/verdot/mod_sounds.cpp`
finds the files, `port/audio/output.c` adds them, and `port/audio/modmidi.c` fades the game's music.

- `verdot_pages_test`: the lines and pages of a talk.
- `tools/scripts_test.py --disc ISO`: the mods of `tests/scripts` and the example in the game itself. Not among the ctest tests, as it
  needs the disc.
