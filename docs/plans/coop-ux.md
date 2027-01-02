# Co-op: easier to start, clearer to play, rules and public rooms

2027-01-01, on `feat/coop`. The code: `port/include/port/coop.h` (the room, the menu's and the game's calls),
`port/coop/coop_room.hpp` (who may say what), `port/coop/coop_message.hpp` (the messages), `game/coop.c` (the game's side).
The service is Verdite's (`third_party/verdite-online/PROTOCOL.md`); its source is in verdite1, `online/service`.

The owner's decisions, 2027-01-01: no panel that explains co-op; Go to Friend is on by default; falling works as in Verdite1
(its `docs/COOP_PLAN.md`, "Death"); no friendly fire, since players pass through each other; public rooms are wanted.

## What stays true

- Everything another player sends is hostile until checked. Each new message gets its ranges in `coop_message.hpp`, its
  sender rule in `coop_room.cpp`, and its forged and random cases in the tests.
- All traffic is relayed; no player learns another's address. A guest's own game is never changed.
- Players pass through each other and cannot hurt each other.
- No function is added to the game's own `.c` files: that changes the mods' interface. New game code goes in `game/`.
- `game/coop.c` is already 1,300 lines. New parts are files of their own.

## Done

Everyone goes back to the latest save, quick saves and guests' saves included; a guest's save waits until the host can
save; Send Away lasts for the room; a new guest's starting kit survives a fall before the first save.

## Phase 1: starting and joining

**Built 2027-01-01**, all five. Also found and put right: co-op's messages were never on the screen (its code was built with the
menu's empty stand-ins), and a guest who was down when the room ended could not get home. Not yet seen: the languages
other than English in the menu (they need their discs), and a real controller on the letter picker.

Today the request waits for the menu to close, the host has to open the menu again for the code, and a guest needs a game
in play.

1. **Host a Room closes the menu itself** (`port_player_ui_close`). When the room opens, its code is copied and shown as a
   notice. If the game cannot open it yet (an event, a message), the row's note says so and it opens when it can.
2. **Join with a Code closes the menu itself** once the code is typed. The notice follows the stages it goes through.
3. **Paste:** a code on the clipboard fills the line when Join is chosen, if it is a valid one and not this player's own.
4. **Join from the title screen.** `Quick_PollTitle` is where a quick load starts a session from there; an arrival does the
   same. Leaving goes back to the title screen.
   - First: `own_game != NULL` is what marks a guest all through `game/coop.c`. A guest from the title has none, so the
     role becomes a value of its own (`COOP_HOST`, `COOP_GUEST`), in a change that alters nothing else.
   - Risk: the arrival runs before any map is loaded. `Quick_RestartOnMap` reads the current map slot and needs a way in
     without one.
5. **Codes on a controller:** the code line can be typed only on a keyboard. A letter picker for the 31 letters codes use.

Done when: host and guest are in a room with one choice each, and a guest can come and go from the title screen.

## Phase 2: knowing what the others are doing

**Built 2027-01-01.** Apart from the plan: the party display and the fallen player's line are drawn with the menu's RmlUi
(`port/ui/party_view.cpp`), not with the HUD's packets, so they have the menu's letters in every language.

1. **Party display** (`game/coop_party.c`, drawn with `game/hud_packet.h` like the enemy health bar): for each friend the
   name, a health bar, the map when it is not this one (`port_teleport_map_name`), and when they are down. All of it is
   in `Pose` already. A switch in the Co-op tab, on by default. Names outside ASCII show as they do over heads.
2. **Falling, as in Verdite1.** A fallen player sees through a living friend's eyes: the one before, else the nearest on the
   map, else the first in the room. Attack or Action moves to the next. They come back beside the friend they are watching,
   after 3 seconds at least, once that friend is out of a fight, or when the longest wait is over.
   - Out of a fight: no hit taken or dealt for 4 seconds and no enemy after them, judged on that friend's own machine and
     told in its pose. Today's rule is an enemy within a distance, and only when both are on one map.
   - The screen names who is watched. The view follows to another map by loading it, as returning there does today.
   - While down a player is out of the world: no enemy goes after them, and a kill gives them nothing.
   - To find out first: where the camera takes its place from, and what else reads the player's place (scripts, map changes).
3. **Connection:** a friend not heard from for 3 seconds is marked in the party display, where now the figure vanishes.

Done when: a player can tell, without the menu, who is where, who is down, and why they are waiting.

## Phase 3: host rules

**Built 2027-01-01** (`game/coop_rules.h`; falling: `game/coop_fallen.h`). Enemy Health leaves the last boss alone.

One message, `Rules`, from the host: with the Welcome, and again on a change. The last ones used are kept in settings.
Guests see them in the same rows, not changeable. `game/coop_rules.h` holds the values and answers the questions the game asks.

| Rule | Choices | As today |
|---|---|---|
| Enemy Health | Normal, +25%, +50%, +100% for each extra player | Normal |
| Longest Wait | 10, 30 or 60 seconds | 30 seconds |
| Go to Friend | Off, On | (new, on) |

- **Enemy Health.** The machine that runs a creature takes off less damage, by the number of players on that map. Hit points
  themselves do not change, so health bars, saves and mods see the game's own numbers. What rounding leaves is carried over
  to the next hit. Instant kills still kill.
- **Longest Wait.** The most a fallen player waits for the friend they watch to be out of a fight.
- **Go to Friend.** A Co-op row for each friend, which puts this player beside them (`return_beside`, without its healing).
  Not with an enemy near either, in the air, in an event, or within 30 seconds of the last.

Order: the message and Enemy Health, Longest Wait, Go to Friend.

## Phase 4: the last boss together

**Built 2027-01-01** (`game/coop_last_boss.h`; the creatures' shots: `game/coop_shots.h`). Not played by hand yet.

Its fight counts hits, not hit points (`dark_one_hits_left`), and each machine now runs its own. The host's count becomes
the room's: guests' hits are sent to it, its steps and place come back as a creature's do, and its end comes to everyone
at once. First a look at its scripts and its room, since what it does besides moving is not yet known. The same work covers
shots and poison from creatures another machine runs, if they turn out to go the same way.

## Phase 5: public rooms

**Built 2027-01-01** (`port/coop/coop_listing.hpp`, `coop_wire.hpp`, `game/coop_pack.h`). Apart from the plan:

- The host's rules stand beside the list while a room has the focus, in place of a page with Join and Back. They are all there,
  not only those that differ. The map is there too, since its name does not fit in the row.
- The map goes in the service's new `note` with the rules (`MAP,ENEMY_HEALTH,LONGEST_WAIT,GO_TO_FRIEND`): map numbers go past the
  `floor`'s 99. The service's new frame is called `remove`.
- With the service as it is now, public rooms are listed and can be joined, without the map and the rules, and a removal holds by
  the install's number alone. The service's change is made and tested but not deployed.

**Separate Gold and Items was replaced on 2027-01-01** by one hero and one bag for the whole party, in every room, with no setting
(the next section). Hosting first keeps the game as it was: General, Earlier Save, marked Before Co-op. The last three rooms' stay.

Left: a stranger in a public room can spend or sell what is the party's; Before Co-op and Remove Player are what answers that. A
removed player's address keeps out everyone who shares it.

Not before the two protections, since the players are strangers.

1. **A removal that holds.** Today's goes by a number the removed game sends, which a changed game can lie about. The service
   gets a `refuse` frame from the host: that peer's address may not join again while the room lasts. The host never sees
   the address.
2. **Separate gold and items** (replaced, see below), a rule, on for public rooms. Gold is not shared any more. Items are in three kinds: keys and
   story items stay shared; what lies in the world can be taken once by each player; what a creature drops is each
   player's own. The list of keys and story items comes from the game's item table and is checked by hand. A guest's pack is
   then kept with their character.
3. **The list.** Host gets Room: Private or Public. A public code begins with P, which this game now refuses, and the host's name
   is limited to ASCII by the service. The client code for the list (`vo_lobby`) is there.
   - A row: host, map, players, and the rules that are not as the game has them. The map fits the service's `floor`
     (0 to 99). The rules need one more field in `describe`, at most 32 bytes that the service only passes on.
   - Full rooms are shown and cannot be chosen. The service lists only rooms of the same version.
   - Joining shows the host's rules first, with Join and Back.
4. **Names from strangers** are drawn as they are now: checked, no control characters, 16 bytes. No chat.

The service's two changes are additions: Verdite1's games keep working as they are. It is deployed only when the owner says so.

## One hero, one bag

**Built 2027-01-01**, the owner's design (`game/coop_growth.h`, `game/coop_pack.h`, `game/coop_gear.h`, `port/coop/coop_wardrobe.hpp`).

- **The party is one character.** Experience, level, the limits of HP and MP, strength, magic, spells and weapon skill are
  everyone's, whoever earns them; the bare hands' skill too. Each player's own: HP and MP left, what they have on, the spell and the
  shortcut chosen. Who joins late has the same strengths at once, and starts with bare hands and full health.
- **One bag**: items, gold and the shops' stock. A fruit counts once, for all. Who found, bought or sold what is told to the others.
  Wear and sharpening belong to the piece. What the smith has, no one has.
- **One wearer for each piece of gear.** In the others' lists it is grey with the wearer's name, and cannot be worn, sold or given to
  the smith. Of two who put it on at once the host's machine says who has it; the other's comes off. Who leaves, leaves it in the
  bag; who comes back puts on what is still free. Who is down keeps theirs on.
- **A colour for each player**, the same on every screen: the equipment screen's E, the name over the head and in the party display.
  The colour is the seat's (`Seats`), which the host gives out and a player keeps until they leave. The name stands beside it, for
  who cannot tell the colours.
- **Sums are the host's.** Guests tell what they added or took, the host tells what it came to. So two who spend at once are both
  counted. Two who use the last one at once both get its effect, and the count stops at none.

## Friends' attacks

Built 2027-01-01. A friend's spells, weapon magic and arrows are seen, and their swings, bows and spells heard, from where they stand.

- The caster's machine tells each cast (`Cast`: magic, strength, place, angles, and the time on its pose clock). The others hold it until
  they show the caster at that time, and drop it when it is over a second late.
- It is the game's own effect, begun for a stand-in owner (`game/coop_friend_shots.h`). It hurts nobody: the caster's machine alone tells
  hits. Only spells and weapon magic can be told, never a creature's.
- All friends' effects together begin only while they hold less than half of the game's pool (the largest spell grows to some 150 of 384).
- Their sounds are loaded into five banks of sound memory the game leaves free, the longest unused going first (`game/coop_banks.h`).
- Not shown: spells that only act on their caster, such as healing.

## Connections that are lost

Built 2027-01-02 (`port/coop/coop_rejoin.hpp`, `Ending` and `HostMemory` in `coop_room.hpp`). A lost connection is tried again for two minutes,
by itself.

- **A guest's** game stands still meanwhile (the menu works, and Leave Room). It comes back where it stood, with what it had on.
  If the party has gone back to a save since, or the guest was down, it comes back beside the host.
- **The host** plays on, and opens the room again with the same code. Who was removed stays out; who returns keeps their colour.
- A host that leaves or quits says so (`Ended`), and the guests go home at once. One that crashed is waited for.
- The service holds the place of a player it no longer hears for up to a minute. A guest gets in beside its old self, which the host then
  drops. A host has to wait for it: in a test it was back after 73 seconds.

## Enemy Damage

Built 2027-01-02. What enemies' hits take off each player: +10%, +25% or +50% for each extra player on the map. Traps and falls stay as they
are. Who is down does not count, as with Enemy Health.

## Discord

Built 2027-01-02 (`port/include/port/discord_presence.h`). It waits for the owner's application ID (`PORT_DISCORD_APPLICATION`); until then
`KF4_DISCORD_APP` stands in for it.

- The host's status shows the party and carries the room's code, while there is a place left. It is off unless Discord Presence is on.
- Ask to Join: a notice, and Let In in the Co-op menu for a minute.
- Join: as with a typed code. If the game is not running, Discord starts the launcher by `discord-<ID>://`, which each release's launcher
  registers. Not on macOS, where Discord wants a file of its own.

## Words

Labels are in Title Case as in the rest of the menu. Every new one goes into the five translations. A help text is there only where
the label leaves a real question.

| Where | English |
|---|---|
| Room open | Room open. Code copied: ABCD-EFGH |
| Clipboard refused it | Room open. Code: ABCD-EFGH |
| Waiting for an event | Waiting for the current event to end |
| Hosting from the title screen | Load or start a game to host |
| Joining | Connecting... / Loading the host's world... |
| Host a Room, help | Up to 3 others can join with the code. Your game is saved first. |
| A find | Guyra found Knight Sword / Guyra found 30 gold |
| Bought, sold | Guyra bought Herb / Guyra sold Knight Sword |
| Gear another has on, chosen | Worn by Guyra |
| Gear another was quicker to put on | Knight Sword is worn by Guyra |
| Earlier Save, note | Before Co-op |
| Join with a Code, help | You share the host's items and level. Your current game is saved first. |
| Send Away, renamed | Remove Player |
| its help | They can't rejoin this room. |
| Guest, host saved | Host's game saved |
| Guest, asked to save | Saving the host's game... |
| Party switch | Party Display |
| Party, a fallen player | Down |
| Party, not heard from | Reconnecting |
| Connection lost | Connection lost. Reconnecting... / Reconnected |
| Asked on Discord | Guyra asked to join on Discord. See the Co-op menu. |
| its row | Let In |
| Join chosen on Discord, in a room | Leave this room to join another |
| Fallen | Watching Guyra |
| Fallen, with others to watch | Next Player (the button before it) |
| All down | Returning to the last save |
| Rules | Enemy Health, Enemy Damage, Longest Wait, Go to Friend |
| Enemy Health, choices | Normal, +25%, +50%, +100% |
| Enemy Damage, choices | Normal, +10%, +25%, +50% |
| its help | Added for each extra player on the map. |
| Longest Wait, choices | 10 seconds, 30 seconds, 60 seconds |
| its help | Fallen players return sooner if the friend they're watching is out of combat. |
| Go to Friend, refused | Enemies nearby / Available in 20 seconds |
| A guest's rule rows, note | Set by the host |
| Room | Private, Public |
| its help | Public rooms are listed for everyone. |
| The list | Public Rooms |
| empty | No public rooms |
| cannot load | Couldn't load rooms / Retry |
| Row | Join Room: Guyra, 2/4 |
| the same, hosting | Can't be changed while the room is open. |

## Checks for each phase

- Unit tests: each message there and back, cut short, out of range, forged by a guest; each rule's sums; the role through arriving,
  falling and leaving. Under ASan and UBSan, and TSan once (the menu, the game and the network are on different threads).
- Live, headless: host and guest through the service. Phase 1 adds the title screen; phase 3 a run for each rule; phase 5 a
  stand-in service on this computer before the real one.
- In a window: every new text in English, German and Japanese, at 4:3 and wide.
- Before a release: four players, two homes, Windows, and a full fight with the last boss.

Order: 1, 2, 3, 4, 5. Each is its own pull request on top of the last.
