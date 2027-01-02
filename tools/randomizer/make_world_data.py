#!/usr/bin/env python3
"""Writes the randomizer's table of the world (port/randomizer/world_data.inc) from the disc, the walks of survey.py and
the rules of world_rules.py: the regions, what opens the ways between them, and every find with the numbers in the map
files that name its item. Only facts about places are written, nothing of the game's own data.

    python3 tools/randomizer/make_world_data.py --disc <image.iso> --survey out/world-survey

The rows are those of port/randomizer/world.hpp.
"""
import argparse
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import solve  # noqa: E402
from world_graph import MOST_FALL_SPEED, components  # noqa: E402
from world_rules import (GOAL, KEPT, KEPT_MAPS, SINKS, STAGED, STAGED_SHUFFLED, STARTING_ITEMS)  # noqa: E402

OUT = os.path.join(HERE, "..", "..", "port", "randomizer", "world_data.inc")
ITEMS = 380
SPAWN_NAMES_ITEM = 1 << 62  # (MapItem_DropFromEnemy: this creature drops its own item, not its kind's)
WEAK_KINDS = (21,)  # a broken container drops its item on the ground, where later drops can push it out


class Table:
    def __init__(self, walk):
        self.walk, self.graph, self.world = walk, walk.graph, walk.world
        self.needs, self.spends = [()], []
        self._regions()

    def _regions(self):
        graph, needs = self.graph, self.walk.needs
        extra = lambda i, t: tuple(p for p in needs[t] if p not in needs[i])

        def follow(i):
            if needs[i] is None:
                return None
            return [t for t, speed in graph.steps[i] if speed <= MOST_FALL_SPEED and needs[t] is not None and not extra(i, t)]

        self.comp, _ = components(len(graph.nodes), follow)
        ways = collections.defaultdict(set)
        for i, c in enumerate(self.comp):
            if c < 0:
                continue
            for t, speed in graph.steps[i]:
                if speed <= MOST_FALL_SPEED and needs[t] is not None and self.comp[t] != c:
                    ways[c].add((self.comp[t], extra(i, t)))
            for t, need in self.walk.links.get(i, ()):
                ways[c].add((self.comp[t], tuple(need) + extra(i, t)))
        start = self.comp[self.walk.node_near(*solve.START)]
        seen = self._flood(start, lambda c: (t for t, _ in ways[c]))
        back = collections.defaultdict(set)
        for c in seen:
            for t, _ in ways[c]:
                back[t].add(c)
        home = self._flood(start, lambda c: (b for b in back[c] if b in seen))
        # a place a need only wants reached may have no way back (a fight's arena opens when it is won): kept, with its way in
        wanted = {self.comp[n] for key in self._reached_by_needs() for n in self._nodes(key) if self.comp[n] in seen}
        home_or_wanted = home | self._flood_all(wanted - home, lambda c: (b for b in back[c] if b in seen))
        order = [start] + sorted(home_or_wanted - {start})
        self.number = {c: i for i, c in enumerate(order)}
        self.regions = len(order)
        self.ways = []
        for c in order:
            for t, need in ways[c]:
                if t in self.number:
                    self.ways.append((self.number[c], self.number[t], need))
        self.joined, self.first_spot = {}, self.regions

    def _reached_by_needs(self):
        every = set(self.walk.needs) | {n for links in self.walk.links.values() for _, n in links} | set(STAGED.values()) | set(SINKS)
        return {p for need in every if need for p in need if p[0] in ("reach", "at")}

    def _nodes(self, p):
        return self.graph.reach.get(p[1:], ()) if p[0] == "reach" else [self.walk.node_near(*p[1:])]

    @staticmethod
    def _flood(start, follow):
        return Table._flood_all({start}, follow)

    @staticmethod
    def _flood_all(starts, follow):
        seen, stack = set(starts), list(starts)
        while stack:
            for t in follow(stack.pop()):
                if t not in seen:
                    seen.add(t)
                    stack.append(t)
        return seen

    def region_of(self, comps):
        """the region of a place: its own, or a new "spot" that each of several leads to; None when it can't be reached"""
        found = frozenset(self.number[c] for c in comps if c in self.number)
        if not found:
            return None
        if len(found) == 1:
            return next(iter(found))
        if found not in self.joined:
            self.joined[found] = self.regions
            self.regions += 1
            for r in sorted(found):
                self.ways.append((r, self.joined[found], ()))
        return self.joined[found]

    def reach(self, key):
        return self.region_of({self.comp[n] for n in self.graph.reach.get(key, ()) if self.comp[n] >= 0})

    def part(self, p):
        if p[0] == "never":
            return ("Never", 0)
        if p[0] == "item":
            return ("Item", p[1])
        if p[0] == "spend":
            if (p[1], p[2]) not in self.spends:
                self.spends.append((p[1], p[2]))
            return ("Spend", self.spends.index((p[1], p[2])))
        region = self.region_of({self.comp[n] for n in self._nodes(p) if self.comp[n] >= 0})
        return ("Region", region) if region is not None else ("Never", 0)

    def need(self, parts):
        parts = tuple(sorted({self.part(p) for p in parts}))
        if any(p[0] == "Never" for p in parts):
            parts = (("Never", 0),)
        if parts not in self.needs:
            self.needs.append(parts)
        return self.needs.index(parts)


def words_of(world, m, slot, item):
    """where the scripts that hand over fixed item `slot` of map m name that item, to see whether it was taken"""
    words = world.item_words(m)
    scripts = {s for s, command, _, value in words if command == "StartItemPickup" and value == slot}
    return sorted({at for s, command, at, value in words if s in scripts and value == item and command in ("items", "GetItemCount")})


def openers(table, taken, holds):
    """the items something of the world waits for"""
    every = set(table.walk.needs) | {n for links in table.walk.links.values() for _, n in links} | set(STAGED.values()) | set(SINKS) | {GOAL}
    return {p[1] for need in every if need for p in need if p[0] in ("item", "spend")} | {holds[k][1] for k in taken}


def lies_within_reach(table, key):
    """whether a find the walk never came to is one the player can have: the walk doesn't know lifts, moving floors, water
    that is let out or jumps. One with nowhere to stand at, that no script fetches, was left over by the game's makers"""
    m, kind, index = key
    if table.graph.reach.get(key) or kind == "S":  # (a creature comes to the player)
        return True
    fetched = ("MoveItemTo", "MoveItemBy", "StartItemPickup")
    return kind == "I" and any(command in fetched and value == table.world.maps[m].items[index]["id"]
                               for _, command, _, value in table.world.item_words(table.world.maps[m]))


def places(table, taken, holds):
    """rows (need, region, item, kind, [(map, offset)], name). A find the walk never came to holds something else too, but
    its need is never met: nothing the player has to have is put there"""
    world, rows, opens = table.world, [], openers(table, taken, holds)
    for key, (item, chest_key) in sorted(holds.items()):
        m, kind, index = key
        place = world.maps[m]
        region = None if key in STAGED else table.reach(key)
        proven = key in taken and (key in STAGED or region is not None)
        if item >= ITEMS or not proven and (item in opens or not lies_within_reach(table, key)):
            continue
        need = table.need((("never",),) if not proven else STAGED.get(key, ()) + ((("item", chest_key),) if chest_key else ()))
        kept = key in KEPT or m in KEPT_MAPS or key in STAGED and key not in STAGED_SHUFFLED
        at, strength = [], "Strong"
        if kind == "I":
            row = place.items[index]
            kept |= row["cap"] != 1 or row["chance"] < 100 and key not in STAGED_SHUFFLED  # (chance 0: a script places it)
            at = [row["offset"] + 0x30]
            if row["id"]:
                at += words_of(world, place, row["id"], item)
        elif kind == "O":
            row = place.objects[index]
            at = [row["offset"] + 0x44]
            strength = "Weak" if world.kind(row) in WEAK_KINDS else "Strong"
        else:
            row = place.spawns[index]
            at, strength = [row["offset"] + 0x38], "Weak"
            kept |= not row["flags"] & SPAWN_NAMES_ITEM
        if kind == "S":
            strength = "Creature"
        elif strength == "Weak":
            strength = "Container"
        else:
            strength = "Ground" if kind == "I" else "Chest"
        if kept and not proven:
            continue
        rows.append((need, region or 0, item, "Kept" if kept else strength, [] if kept else [(m, a) for a in at],
                     "map %d %s%d, %s%s" % (m, kind, index, world.item_names[item].strip(), "" if proven else ", unproven")))
    return rows


# The shops' gear on a new game (initial_trade_stock_1 to _4, core/game.c): shop -> items it has one of
SHOP_GEAR = {
    1: (156, 200, 224, 254, 277, 333),
    2: (158, 161, 178, 198, 201, 202, 258, 310),
    3: (166, 173, 204, 230, 260, 303, 338),
    4: (206, 211, 255, 262, 279, 281, 288, 306, 337, 340),
}
STAND_IN = 134  # the Red Guide Stone: seen in place of an item that has no model to lie in the world with
FIRST_GEAR = 150  # (ITEM_WEAPON_FIRST: from here on the player can have only one of each)


def shop_places(table):
    """a shop's gear, as places: the "map" of its number is the shop's"""
    return [(0, 0, item, "Shop", [(shop, 0)], "shop %d, %s" % (shop, table.world.item_names[item].strip()))
            for shop, items in sorted(SHOP_GEAR.items()) for item in items]


def traits(world):
    """items without a model to lie in the world with, and those the player can have only one of"""
    lying = {k for m in world.maps.values() for k in m.item_kinds}
    bare = [i for i in range(1, ITEMS) if world.item_names[i].strip(" ~") not in ("", "None") and world.item_model[i] not in lying]
    single = [i for i in range(1, FIRST_GEAR) if world.item_common[i][0x0E] & 2]
    return bare, single


def item_models(world):
    """rows (kind, map, offset, size): where each kind's model and texture lie, one after the other; every map that has a
    kind has the same bytes"""
    rows = {}
    for number, place in sorted(world.maps.items()):
        at = struct.unpack_from("<I", place.data, 0x20)[0]
        for kind in place.item_kinds:
            model = struct.unpack_from("<I", place.data, at)[0]
            size = model + struct.unpack_from("<I", place.data, at + model)[0]
            rows.setdefault(kind, (kind, number, at, size))
            at += size
    return sorted(rows.values(), key=lambda r: (r[1], r[2]))


def write(path, table, rows, goal, sinks):
    out = ["/* Made by tools/randomizer/make_world_data.py: do not edit. The rows are described in world.hpp. */", ""]
    parts, needs = [], []
    for need in table.needs:
        needs.append("{%d, %d}" % (len(parts), len(need)))
        parts.extend("{PartKind::%s, %d}" % p for p in need)
    ways = sorted({(a, b, table.need(n)) for a, b, n in table.ways})
    if len(table.needs) != len(needs):
        raise SystemExit("a need was made while writing")
    numbers = [(a, m) for row in rows for m, a in row[4]]

    def rowset(name, type_name, lines):
        out.append("constexpr %s %s[] = {" % (type_name, name))
        line = "   "
        for text in lines:
            if len(line) + len(text) > 117 or "//" in line:
                out.append(line)
                line = "   "
            line += " " + text
        out.extend([line, "};", ""])

    out += ["constexpr int kRegionCount = %d;" % table.regions, "constexpr int kFirstSpot = %d;" % table.first_spot, "constexpr int kGoalNeed = %d;" % goal, ""]
    rowset("kParts", "Part", [p + "," for p in parts])
    rowset("kNeeds", "Need", [n + "," for n in needs])
    rowset("kSpends", "Spend", ["{%d}, // %s" % (item, name) for item, name in table.spends])
    rowset("kSinks", "std::uint16_t", ["%d," % s for s in sinks])
    rowset("kWays", "Way", ["{%d, %d, %d}," % w for w in ways])
    rowset("kItemNumbers", "ItemNumber", ["{%d, 0x%X}," % (m, a) for a, m in numbers])
    lines, first = [], 0
    for need, region, item, kind, at, name in rows:
        lines.append("{%d, %d, %d, PlaceKind::%s, %d, %d}, // %s" % (need, region, item, kind, first, len(at), name))
        first += len(at)
    rowset("kPlaces", "Place", lines)
    rowset("kStartingItems", "std::uint16_t", ["%d," % i for i in STARTING_ITEMS])
    bare, single = traits(table.world)
    rowset("kNoModel", "std::uint16_t", ["%d," % i for i in bare])
    rowset("kSingle", "std::uint16_t", ["%d," % i for i in single])
    models = item_models(table.world)
    lying, stand_in = {m[0] for m in models}, table.world.item_model[STAND_IN]
    rowset("kItemModels", "ItemModel", ["{%d, %d, 0x%X, 0x%X}," % m for m in models])
    rowset("kStandIns", "StandIn", ["{%d, %d}," % (table.world.item_model[i], stand_in) for i in STARTING_ITEMS
                                    if table.world.item_model[i] not in lying])
    with open(path, "w") as f:
        f.write("\n".join(out))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--disc", required=True)
    parser.add_argument("--survey", required=True)
    parser.add_argument("--out", default=OUT)
    args = parser.parse_args()
    walk = solve.load(args.disc, args.survey)
    holds = solve.finds(walk.world)
    _, taken, _ = solve.play(walk, holds)
    table = Table(walk)
    rows = places(table, taken, holds) + shop_places(table)
    goal, sinks = table.need(GOAL), [table.need(s) for s in SINKS]
    for _, _, n in list(table.ways):
        table.need(n)
    write(args.out, table, rows, goal, sinks)
    print("%d regions, %d ways, %d needs; places: %s" % (table.regions, len(table.ways), len(table.needs),
                                                         dict(collections.Counter(r[3] for r in rows))))


if __name__ == "__main__":
    main()
