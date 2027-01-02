"""What opens each gate of the world: our own reading of the game's scripts (disc_world.py) against the walk of
world_graph.py. A gate is a map object the player cannot pass until its need is met; every door, box and breakable
thing that isn't here opens freely, and every other solid object never moves.

A need is a tuple of parts, all of them wanted:
    ("item", N)          has item N (it is kept)
    ("spend", N, name)   gives up one item N there, once (name: the one use; gates sharing a name share it)
    ("at", M, X, Y, Z)   can stand at that place of map M
    ("reach", M, K, I)   can reach map M's thing I of kind K: "O" object, "S" creature, "I" item
    ("event", name)      EVENTS[name] has happened
"""

RUSTY_KEY, WIDDA_KEY, SERRAKS_KEY, ENGINEERS_KEY, CRAFTSMANS_KEY = 49, 52, 55, 56, 57
PRIESTS_KEY, KINGS_KEY, JAIL_KEY = 58, 59, 51
SYMBOL_OF_PASSAGE = 12  # the kind of map object
RELEASE_ROCK, ALTAR_KEY, KEYSTONE, FOREST_DEW, BLACK_EYE = 104, 105, 106, 120, 130
STRANGE_EGG, IDOL_OF_SORROW, RING_OF_WISDOM = 125, 149, 352
ICON_OF_ICE = 101

TWIN_ROCKS = (("spend", RELEASE_ROCK, "map 110 upper"), ("spend", RELEASE_ROCK, "map 110 lower"), ("reach", 110, "O", 0),
              ("reach", 110, "O", 1))

GATES = {
    (2, 25): (("item", RUSTY_KEY),),
    (5, 17): (("spend", ALTAR_KEY, "altar door"),),
    (6, 3): (("item", RING_OF_WISDOM),),  # (worn: "You're not kingly")
    (6, 8): (("item", KINGS_KEY),),
    (6, 37): tuple(("spend", BLACK_EYE, "black eye %d" % i) for i in range(4)),
    (6, 97): (("item", PRIESTS_KEY),),
    (12, 9): (("item", ENGINEERS_KEY),),
    (13, 91): (("spend", FOREST_DEW, "forest dew"),),
    (15, 9): tuple(("reach", 15, "S", i) for i in ()),
    (18, 1): (("item", CRAFTSMANS_KEY),),
    (19, 1): (("item", CRAFTSMANS_KEY),),
    (22, 14): (("item", WIDDA_KEY),),
    (22, 230): (("reach", 22, "O", 232),),
    (22, 229): (("reach", 22, "O", 231),),
    (23, 52): (("item", WIDDA_KEY),),
    (30, 1): (("at", 30, 3200, -1330, -4800),),
    (30, 2): (("at", 30, -4000, -1330, -3300),),
    (30, 4): (("at", 30, -6400, -700, 200),),
    (32, 9): (("spend", STRANGE_EGG, "merchant's egg"),),
    (34, 0): (("reach", 34, "O", 1),),
    (34, 7): (("item", SERRAKS_KEY),),
    (34, 8): (("item", SERRAKS_KEY),),
    (36, 4): (("reach", 36, "O", 53),),
    (36, 5): (("reach", 36, "O", 53),),
    (37, 0): (("item", JAIL_KEY),),
    (37, 1): (("item", JAIL_KEY),),
    (38, 23): (("at", 38, 4000, -120, 0),),
    (96, 43): (("at", 96, 0, 0, 600),),
    (97, 11): (("spend", RELEASE_ROCK, "map 97 west"), ("spend", RELEASE_ROCK, "map 97 east")),
    (97, 12): (("spend", RELEASE_ROCK, "map 97 north"), ("reach", 97, "O", 25)),
    (100, 9): (("reach", 100, "O", 76),),
    (100, 30): (("reach", 100, "O", 77),),
    (102, 15): (("item", PRIESTS_KEY),),
    (102, 16): (("at", 102, 800, 0, -11000),),
    (104, 1): (("reach", 104, "O", 23),),
    (104, 10): (("reach", 104, "O", 56),),
    (108, 0): (("reach", 108, "O", 1),),
    (108, 7): (("spend", RELEASE_ROCK, "map 108"), ("reach", 108, "O", 45)),
    (110, 6): (("at", 110, -13700, 3090, 2600),),
    (110, 14): TWIN_ROCKS,
    (110, 15): TWIN_ROCKS,
    (111, 23): (("at", 111, -5600, 4050, 9600),),
    (112, 5): (("item", SERRAKS_KEY),),
    (113, 1): (("reach", 113, "O", 2),),
    (113, 34): (("item", WIDDA_KEY),),
    (113, 58): (("reach", 113, "O", 59),),
}

# objects that move out of the way by themselves, or that the player breaks
MOVING = {(0, 58), (2, 39), (32, 3), (98, 57), (110, 12), (110, 13)}

# (from, to, need, both ways): ways the walk can't see, because something moves. Places are (map, x, y, z).
LINKS = (
    ((100, -1700, -200, 0), (100, -2800, -200, 0), (("spend", KEYSTONE, "map 100 west"), ("reach", 100, "O", 19)), True),
    ((100, 0, -200, -2800), (100, 0, -200, -4100), (("spend", KEYSTONE, "map 100 south"), ("reach", 100, "O", 12)), True),
    ((100, 0, -200, 2800), (100, 0, -200, 4100), (("spend", KEYSTONE, "map 100 north"), ("reach", 100, "O", 15)), True),
    ((107, -2800, 2600, 0), (107, -4100, 2600, 0), (("spend", KEYSTONE, "map 107 west"), ("reach", 107, "O", 9)), True),
    ((107, 0, 2600, 2800), (107, 0, 2600, 4100), (("spend", KEYSTONE, "map 107 north"), ("reach", 107, "O", 8)), True),
)

# A wand used on a Symbol of Passage takes the player to the Marker its Guide Stone stands on (MapChange_StartPassage).
# Two stones stand on theirs in a new game (trigger_items, core/game.c). Stones the player has placed are not counted on.
GREEN_WAND, BLUE_WAND = 140, 141
PASSAGES = (
    (GREEN_WAND, (102, 850, 0, -10950)),
    (BLUE_WAND, (13, 5600, -70, -400)),
)

# finds that a script puts in place, or hands over: what must be reached for it, in place of the find's own spot
STAGED = {
    (5, "I", 0): (("reach", 5, "S", 4),),
    (8, "I", 6): (("reach", 8, "S", 0),),
    (15, "I", 1): (("reach", 15, "S", 14),),
    (20, "I", 2): (("reach", 20, "S", 0),),
    (26, "I", 3): (("reach", 26, "S", 0),),
    (28, "I", 0): (("reach", 28, "S", 0),),
    (42, "I", 0): (("reach", 42, "O", 0),),
    (44, "I", 1): (("at", 44, -9007, 2956, -14634),),  # (in a nest overhead: breaking object 27 drops it there)
    (96, "I", 0): (("reach", 96, "O", 33),),
    (97, "I", 1): (("reach", 97, "S", 0),),
    (97, "I", 2): (("reach", 97, "O", 10),),
    (98, "I", 2): (("reach", 98, "S", 1),),
}

# finds of STAGED that may hold something else: one script gives them, once, and it was read to the end
STAGED_SHUFFLED = {(5, "I", 0), (15, "I", 1), (20, "I", 2), (26, "I", 3), (97, "I", 1), (97, "I", 2)}

# finds that stay as the disc has them: one thing in several places or at several times, which the game tells apart by flags
KEPT = {(0, "I", 6), (96, "S", 8), (100, "I", 0), (100, "I", 2), (107, "I", 0), (107, "I", 2), (96, "I", 0), (2, "I", 1),
        (2, "I", 0), (0, "I", 3), (8, "I", 2), (8, "I", 6), (44, "I", 5)}
KEPT_MAPS = {17, 18, 19}  # the forge at its three times

# places that take something the player may need elsewhere, and give nothing the world opens with
SINKS = (
    (("spend", STRANGE_EGG, "egg of map 26"), ("reach", 26, "O", 1)),
)

# What the player has from the start, and what ends the game: the idol laid on the altar of map 38.
STARTING_ITEMS = (IDOL_OF_SORROW,)
GOAL = (("spend", IDOL_OF_SORROW, "the altar"), ("at", 38, 500, -240, 0))

# The forge is one place at three times: maps 18 and 19 stand where map 17 did once these are met.
MAP_NEEDS = {
    18: (("reach", 25, "S", 0),),
    19: (("reach", 25, "S", 0), ("spend", ICON_OF_ICE, "the forge's fire")),
}
