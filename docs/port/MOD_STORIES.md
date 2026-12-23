# A story without code

`story.json` in a mod says what happens in the game: who speaks and what the player can answer, what is given, opened or changed, what a
shop sells. It is no code, so a mod with one starts on, unless it has scripts too.
[`modding/examples/old_smith`](../../modding/examples/old_smith) is one: a smith who has lost a hammer. In Verdot it is **Story**, in the
Mod tab.

```json
{
  "format": 1,
  "events": [
    {"when": "creature_used", "creature": "smith", "if": [{"is": "has", "item": "hammer"}], "do": [
      {"do": "say", "text": "My hammer!"},
      {"do": "take", "item": "hammer"},
      {"do": "gold", "by": 300},
      {"do": "mark", "name": "friend"}
    ]},
    {"when": "creature_used", "creature": "smith", "do": [{"do": "say", "text": "I had a hammer."}]}
  ]
}
```

## How things are named

- An item, a magic: a number of the game's own, or the name of one of the mod's (`"hammer"`), or of another mod's (`"other-mod/hammer"`).
- A creature: `"smith"`, one of the mod's kinds; `"kind 107"`, any of the game's kind 107; or a number, its place in its map's enemies.
- A map, an object: its number.
- Places are `[x, y, z]` in centimetres, y down, and headings degrees, as in the mod's `maps/`.

## Events

Each has `do`, its steps, and may have `map` (only there), `if` (only when all these hold), `once` (`true`: only the first time in a game)
and `id` (a name for `once`, so that a new version of the mod may put events before it). Of the events marked 1, only the first whose
conditions hold happens; of the others, all.

| `when` | | |
| --- | --- | --- |
| `game_begun` | | the first moment of a game with the mod |
| `map_entered` | | |
| `came_near` | | `position`, `reach` (200) |
| `creature_used` | 1 | `creature`: the game's own words are not said |
| `creature_killed` | | `creature` |
| `object_used` | 1 | `object`, `stays_shut` (`false`; `true`: the game does not do what the object does) |
| `item_used` | 1 | `item`, `used_up` (`false`) |
| `item_picked_up` | | `item` |
| `magic_cast` | | `magic` |
| `put_on` | | `item`: worn, or taken in hand; not told at a load |
| `key_pressed` | 1 | `key`, one of `mod.json`'s |

## Steps

A `creature` or `object` left out is the one the event is about.

| `do` | |
| --- | --- |
| `say` | `text` |
| `ask` | `text`, `choices`: a list of `{"text", "if", "do"}`, 16 at most |
| `notice` | `text`, a line over the game |
| `show_text` | `name`, `text`, `across` (0.5), `down` (0.15): kept on the picture; an empty text takes it away |
| `picture` | `name`, `file`, `across` (0.5), `down` (0.5), `height` (0.2): a PNG of the mod's kept on the screen; without a file it is taken away |
| `hud` | `shown` (true): the game's own HUD, gone or there again |
| `give`, `take` | `item`, `count` (1) |
| `gold`, `experience` | `by` |
| `teach`, `cast` | `magic`: a spell of the game's, or a mod's, learned; any magic cast for nothing |
| `raise` | `attribute` (`hp`, `mp`, `strength`, `magic`), `by` (1) |
| `heal`; `hurt_player`; `spend_mp` | `hp`, `mp`; `by`; `by` |
| `equip`; `take_off` | `item`, one the player carries |
| `afflict`; `cure` | `ailment` (`poison`, `paralysis`, `darkness`, `curse`, `slowness`, `magic_seal`), `seconds` (60); `ailment` |
| `pace` | `percent` (100): how fast the player walks, 400 at most, until the next `pace` or a load |
| `push` | `ahead`, `up`, metres a second: a dash or, upwards, a leap: 12 up is 1.4 metres high, 15 is 2.1 |
| `mark`; `add` | `name`, `to` (1); `name`, `by` (1): a number of the story's own, kept in the save. `{name}` in a text shows it |
| `flag`; `value`; `map_flag` | the game's own story: `flag`, `to` (1); `value`, `to`; `flag`, `to`, `map` (the one the player is in) |
| `warp` | `map`, `position` (its start), `heading` (0). The steps after it are done there |
| `sound`; `music` | the disc's own: `sound`, `bank` (`common`, `map`, `menu`), `volume` (100); `music` |
| `film` | `position`, `looks_at`, `seconds` (0): the picture is seen from a place, towards another, and gets there in so many seconds; the player stands still, unhurt, until `film_end`. The next step is done at once: put a `wait` after it |
| `film_end` | |
| `the_end` | `ending` (`true`): the game is over: its ending, then the title; without it, the title at once |
| `play` | `file` (`"sounds/bell.ogg"`, in the mod's folder), `loudness` (100, percent), `position`, `reach` (2000): a sound of the mod's own, from a place or everywhere |
| `play_music` | `file`, `loudness`, `fade` (2, seconds): the mod's own music in place of the game's, until the next `play_music`, over maps and saves; without a file, back to what `music` says |
| `quest` | `quest`, `stage`: brings one of `quests` to a stage, once, and says so |
| `journal` | shows what there is to do, and what is done |
| `wait` | `seconds` of play |
| `signal` | `object`, `on` (`true`): a door opens or closes, a chest opens, a switch turns |
| `run_script` | `script`, one of the map's own |
| `move` | `object`, `position`, `seconds` (0: at once): moves it there, with who stands on it; the next step waits for it |
| `show` | `object`, `shown` (`true`): there, or neither seen nor in the way |
| `shatter` | `object`: breaks it, when its kind can break |
| `spawn` | `enemy`, its number in the map, and `position`: brings it into play there, or back from death; without it where it belongs |
| `face_player`; `walk` | `creature`; `creature`, `position`, `seconds` (10, at most): for kinds that think |
| `hurt`; `kill` | `creature`, `by`; `creature` |
| `shop` | `shop`, one of `shops` |
| `screen` | `screen` (`trade`, `smith`, `save`), `trader` (0 to 4): the game's own |
| `if` | `if`, `then`, `else` |
| `run` | `steps`, one of `steps` |
| `stop` | the event's steps end here |

## Conditions

Each may also say `"not": true`.

| `is` | |
| --- | --- |
| `marked` | `name`, `at_least` (1) |
| `has`; `wears`; `has_gold` | `item`, `count` (1); `item`; `at_least` |
| `flag`; `value`; `map_flag` | `flag` or `value`, `at_least` (1), and `map` |
| `in_map`; `open`; `alive` | `map`; `object`; `creature`, in play now |
| `has_mp` | `at_least` |
| `ailment` | `ailment`: the player has it |
| `on_ground` | the player stands on something: not in the air, nor in water |
| `level`; `attribute`; `hp_below` | `at_least`; `attribute`, `at_least`; `percent` |
| `quest` | `quest`, `stage`: it has come to it; without a stage, it is begun and not over |
| `setting` | `setting`, one of `mod.json`'s, `value` (1) |
| `chance` | `percent` |

## Steps with names, shops, quests, music and people

- `steps`: `{"trade": [...]}`, done by `{"do": "run", "steps": "trade"}`, also from within themselves.
- `shops`: `{"smithy": {"text", "sells", "buys", "pays_with"}}`. `sells` and `buys` are lists of `{"item", "price", "stock", "if"}`;
  `stock` is how many there are in the whole game (-1: no end). `pays_with` is an item in place of gold.
- `quests`: `{"hammer": {"title", "stages"}}`, `stages` a list of `{"stage", "text", "ends"}`. The journal shows the texts of the stages a
  quest has come to; `"ends": true` puts it among those done. To open the journal with a key, give the mod one in `mod.json` and an
  event `key_pressed` that does `journal`.
- `music`: a list of `map`, `if`, `file`, `loudness` (100) and `fade` (2): the first whose conditions hold is heard over and over, in place of
  the game's music, which comes back where none does. `[{"map": 200, "file": "music/hall.ogg"}]` is music for a mod's map.
- `people`: a list of `{"creature", "map", "if", "does", "path", "reach", "fights", "safe"}` for the mod's kinds with `"thinks": true` in
  `content.json`. `does` is `stand`, `walk` (along `path`, a list of places), `wander` (within `reach`, 400) or `follow`; `fights` is
  `never`, `when_hurt` or `when_near`; `safe`: nothing hurts it. Of those for one creature, the first whose conditions hold counts.

## How it works

What is wrong in the file is said in the log when the game starts, and left out. The marks, what has happened once and what was sold are
`save.story` for the mod's scripts, which may read and change them. The scripts' engine tells it: `verdot/addons/verdot/story/` is what the
stories of every game Verdot makes mods for have in common, and `verdot/addons/verdot/holyland/api/story_words.gd` has all of the above as
tables, which `story.gd` beside it does. Steps from before a load are not gone on with; a wait lasts into another map.

- `verdot_project_test`: the file is copied for the engine.
- `third_party/verdot/tools/story_test.py --godot ...`: each step and condition, without the game.
- `tools/scripts_test.py`: the example, and [`whole_game`](../../modding/examples/whole_game) from its title to its end, in the game itself.
