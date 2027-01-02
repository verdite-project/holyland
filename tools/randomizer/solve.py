"""The order the world opens in: regions of the walk, and which item every step needs.

    python3 tools/randomizer/solve.py --disc <image.iso> --survey out/world-survey
"""
import argparse
import collections
import os
import pickle
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from disc_world import World  # noqa: E402
from world_graph import Graph, MOST_FALL_SPEED  # noqa: E402
from world_rules import (GATES, GOAL, LINKS, MAP_NEEDS, MOVING, PASSAGES, STAGED, STARTING_ITEMS,
                         RING_OF_WISDOM, SYMBOL_OF_PASSAGE)  # noqa: E402

DOOR_KINDS, CONTAINER, PITFALL = (1, 2, 6, 0x11), 21, 0x12
START = (99, -4650.0, 250.0, -7175.0)  # below the ledge a new game begins on


class Walk:
    """The graph with a need on every node and link; needs are met as items and places come."""

    def __init__(self, world, graph):
        self.world, self.graph = world, graph
        self.by_map = collections.defaultdict(list)
        for i, n in enumerate(graph.nodes):
            self.by_map[n.map].append(i)
        self.needs = []
        passable = {}
        for n in graph.nodes:
            need, shut = list(MAP_NEEDS.get(n.map, ())), bool(n.kills)
            for o in n.inside:
                key = (n.map, o)
                if key in GATES:
                    need.extend(GATES[key])
                    continue
                if key not in passable:
                    obj = world.maps[n.map].objects[o]
                    passable[key] = world.kind(obj) in DOOR_KINDS + (CONTAINER, PITFALL) or obj["broken"] or key in MOVING
                shut |= not passable[key]
            self.needs.append(None if shut else tuple(need))
        self.links = collections.defaultdict(list)
        for a, b, need, both in LINKS:
            i, j = self.node_near(*a), self.node_near(*b)
            self.links[i].append((j, need))
            if both:
                self.links[j].append((i, need))

        for m, place in world.maps.items():
            for o in place.objects:
                if world.kind(o) == SYMBOL_OF_PASSAGE:
                    here = self.node_near(m, *o["pos"])
                    for wand, to in PASSAGES:
                        self.links[here].append((self.node_near(*to), (("item", wand),)))

    def node_near(self, m, x, y, z):
        best = None
        for i in self.by_map[m]:
            if self.needs[i] is not None:
                p = self.graph.nodes[i].pos
                far = abs(p[0] - x) + abs(p[1] - y) + abs(p[2] - z)
                if best is None or far < best[0]:
                    best = (far, i)
        return best[1]


class State:
    """What the player has got so far."""

    def __init__(self, walk, start):
        self.walk, self.seen, self.items = walk, bytearray(len(walk.graph.nodes)), collections.Counter()
        self.spent, self.waiting, self.at = {}, collections.defaultdict(list), {}
        self.add(start)

    def part_met(self, part):
        if part[0] == "item":
            return self.items[part[1]] > 0
        if part[0] == "spend":
            return part[2] in self.spent
        if part[0] == "reach":
            return any(self.seen[n] for n in self.walk.graph.reach.get(part[1:], ()))
        if part[0] == "at":
            if part not in self.at:
                self.at[part] = self.walk.node_near(*part[1:])
            return bool(self.seen[self.at[part]])
        raise ValueError(part)

    def met(self, need):
        return all(self.part_met(p) for p in need)

    def add(self, first):
        stack = [first]
        self.seen[first] = 1
        walk = self.walk
        while stack:
            i = stack.pop()
            for t, speed in walk.graph.steps[i]:
                if self.seen[t] or speed > MOST_FALL_SPEED or walk.needs[t] is None:
                    continue
                if walk.needs[t] and not self.met(walk.needs[t]):
                    self.waiting[walk.needs[t]].append(t)
                    continue
                self.seen[t] = 1
                stack.append(t)
            for t, need in walk.links.get(i, ()):
                if not self.seen[t]:
                    if self.met(need):
                        self.seen[t] = 1
                        stack.append(t)
                    else:
                        self.waiting[need].append(t)

    def open_waiting(self):
        """opens what can now be opened (without spending); returns the needs met"""
        opened = []
        again = True
        while again:
            again = False
            for need in list(self.waiting):
                if self.met(need):
                    for t in self.waiting.pop(need):
                        if not self.seen[t]:
                            self.seen[t] = 1
                            self.add_from(t)
                    opened.append(need)
                    again = True
        return opened

    def add_from(self, t):
        self.add(t)


def load(disc, survey):
    cache = os.path.join(survey, "walk.pickle")
    sources = [os.path.join(HERE, f) for f in ("disc_world.py", "world_graph.py", "world_rules.py", "solve.py")]
    if os.path.exists(cache) and all(os.path.getmtime(cache) > os.path.getmtime(s) for s in sources):
        with open(cache, "rb") as f:
            return pickle.load(f)
    world = World(disc)
    walk = Walk(world, Graph(world, survey))
    with open(cache, "wb") as f:
        pickle.dump(walk, f)
    return walk


def finds(world):
    """every find of the disc: (map, kind, index) -> (item, the key its chest wants or 0)"""
    holds = {}
    for m, place in world.maps.items():
        for item in place.items:
            holds[(m, "I", item["index"])] = (item["item"], 0)
        for o in place.objects:
            if world.kind(o) in (3, 4, 21):
                holds[(m, "O", o["index"])] = (o["params"][0], o["params"][1] if world.kind(o) == 4 else 0)
        for s in place.spawns:
            if s["item"] != 0xFFFF and s["item"]:
                holds[(m, "S", s["index"])] = (s["item"], 0)
    return {k: v for k, v in holds.items() if v[0]}


def play(walk, holds):
    """plays the disc's own order, spending where it can: a list of steps, each {opened, spent, found, maps}"""
    world, graph = walk.world, walk.graph
    state = State(walk, walk.node_near(*START))
    state.items.update(STARTING_ITEMS)
    taken, steps, known = set(), [], set()
    while True:
        opened = state.open_waiting()
        here = {graph.nodes[i].map for i in range(len(state.seen)) if state.seen[i]}
        found = []
        for k, (item, key) in holds.items():
            if k in taken or key and not state.items[key]:
                continue
            if state.met(STAGED[k]) if k in STAGED else any(state.seen[n] for n in graph.reach.get(k, ())):
                taken.add(k)
                found.append((k, item))
        state.items.update(i for _, i in found)
        spent = []
        for need in list(state.waiting) + [GOAL]:
            parts = [p for p in need if p[0] == "spend" and p[2] not in state.spent]
            want = collections.Counter(p[1] for p in parts)
            if parts and all(state.part_met(p) for p in need if p[0] != "spend") and all(state.items[i] >= n for i, n in want.items()):
                for p in parts:
                    state.spent[p[2]] = p[1]
                    state.items[p[1]] -= 1
                    spent.append(p)
                break
        if not (found or opened or spent):
            return state, taken, steps
        steps.append({"opened": opened, "spent": spent, "found": found, "maps": sorted(here - known)})
        known |= here


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--disc", required=True)
    parser.add_argument("--survey", required=True)
    args = parser.parse_args()
    walk = load(args.disc, args.survey)
    world = walk.world
    holds = finds(world)
    state, taken, steps = play(walk, holds)
    for n, step in enumerate(steps, 1):
        print("STEP", n, "new maps", step["maps"])
        print("   opened", step["opened"])
        print("   spent", [(world.item(p[1]), p[2]) for p in step["spent"]])
        print("   keys", [(k[0], k[1] + str(k[2]), world.item(i)) for k, i in step["found"]
                          if 47 <= i <= 59 or 100 <= i <= 149 and i not in (145, 146, 147) or i == RING_OF_WISDOM])
    print("finished:", state.met(GOAL))
    print("still shut:", [n for n in state.waiting])
    print("finds reached: %d of %d" % (len(taken), len(holds)))
    print("not reached:", collections.Counter(k[0] for k in holds if k not in taken))


if __name__ == "__main__":
    import solve  # (so that the cache names its classes the same whoever reads it)
    solve.main()
