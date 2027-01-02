"""The floods of survey.py joined into one graph of the whole world: where the player can walk, and which objects stand
in the way.

    python3 tools/randomizer/world_graph.py --disc <image.iso> --survey out/world-survey [--map 5]
"""
import argparse
import collections
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from disc_world import World  # noqa: E402

CELL = 100.0
MOST_FALL_SPEED = 115.0  # units a frame: about 60 of a new character's 50 to 100 points, so such a fall is never asked for
GRAVITY = 20.0 / 3.0  # units a frame each frame
SEAM_FLAT, SEAM_HEIGHT = 200.0, 90.0  # units between the same place as two maps' floods found it


class Node:
    __slots__ = ("map", "pos", "record", "origin", "kills", "inside")

    def __init__(self, map_number, pos, record, origin, kills, inside):
        self.map, self.pos, self.record, self.origin, self.kills, self.inside = map_number, pos, record, origin, kills, inside


class Graph:
    """nodes; steps[i] -> list of (to, speed); reach[(map, kind, index)] -> nodes"""

    def __init__(self, world, folder):
        self.world, self.nodes, self.steps = world, [], []
        self.reach = collections.defaultdict(list)
        self.first, self.edges = {}, set()
        for number in sorted(world.maps):
            self._load(number, os.path.join(folder, "%03d.txt" % number))
        self._join_maps()

    def _load(self, number, path):
        base = len(self.nodes)
        self.first[number] = base
        ladders, ends = collections.defaultdict(list), {}
        for line in open(path):
            p = line.split()
            if p[0] == "N":
                x, y, z = float(p[2]), float(p[3]), float(p[4])
                self.nodes.append(Node(number, (x, y, z), int(p[5]), int(p[6]), int(p[9]) if len(p) > 9 else 0,
                                       frozenset(int(v) for v in p[10:])))
                self.steps.append([])
            elif p[0] == "E":
                a, b = base + int(p[1]), base + int(p[2])
                drop = self.nodes[b].pos[1] - self.nodes[a].pos[1]
                # (a landing on a bridge's model is reported as soft however far the drop)
                fell = (2 * GRAVITY * drop) ** 0.5 if drop > 150 else 0.0
                self.steps[a].append((b, max(float(p[3]), fell)))
            elif p[0] == "V":
                self.edges.add(base + int(p[1]))
            elif p[0] == "T":
                kind = p[1]
                self.reach[(number, kind, int(p[2]))].append(base + int(p[3]))
            elif p[0] == "L":
                ladders[(int(p[1]), int(p[2]))].append(base + int(p[3]))
            elif p[0] == "P":
                ends[(int(p[1]), int(p[2]))] = base + int(p[3])
        for (obj, end), froms in ladders.items():
            other = ends.get((obj, 1 - end))
            if other is not None:
                for node in froms:
                    self.steps[node].append((other, 0.0))

    def _join_maps(self):
        """A map's edge (a step out of it falls) is where a neighbour's floor goes on."""
        grid = collections.defaultdict(list)
        for i, n in enumerate(self.nodes):
            grid[(n.map, int(n.pos[0] // CELL), int(n.pos[2] // CELL))].append(i)
        links = {}
        for a, place in self.world.maps.items():
            for to, origins in place.links().items():
                for o in origins if to in self.world.maps else ():
                    x, y, z = place.origins[o][:3]
                    links.setdefault(a, set()).add((to, x, y, z))
                    links.setdefault(to, set()).add((a, -x, -y, -z))
        self.seams = collections.Counter()
        for i in self.edges:
            n = self.nodes[i]
            for to, x, y, z in links.get(n.map, ()):
                px, py, pz = n.pos[0] + x, n.pos[1] + y, n.pos[2] + z
                best, best_far = None, None
                for cx in range(-2, 3):
                    for cz in range(-2, 3):
                        for j in grid.get((to, int(px // CELL) + cx, int(pz // CELL) + cz), ()):
                            q = self.nodes[j].pos
                            flat = ((q[0] - px) ** 2 + (q[2] - pz) ** 2) ** 0.5
                            if flat > SEAM_FLAT or abs(q[1] - py) > SEAM_HEIGHT:
                                continue
                            far = flat + abs(q[1] - py) + 1000 * len(self.nodes[j].inside)
                            if best is None or far < best_far:
                                best, best_far = j, far
                if best is not None:
                    self.steps[i].append((best, 0.0))
                    self.steps[best].append((i, 0.0))
                    self.seams[(n.map, to)] += 1


def components(count, follow):
    """Tarjan's strongly connected components without recursion: node -> component number (-1 where follow(node) is None)"""
    index, low, comp = [0] * count, [0] * count, [-1] * count
    stack, at, total = [], 1, 0
    for root in range(count):
        if index[root] or follow(root) is None:
            continue
        work = [(root, iter(follow(root)))]
        index[root] = low[root] = at
        at += 1
        stack.append(root)
        while work:
            node, children = work[-1]
            moved = False
            for child in children:
                if not index[child]:
                    index[child] = low[child] = at
                    at += 1
                    stack.append(child)
                    work.append((child, iter(follow(child))))
                    moved = True
                    break
                if comp[child] < 0:
                    low[node] = min(low[node], index[child])
            if moved:
                continue
            work.pop()
            if work:
                low[work[-1][0]] = min(low[work[-1][0]], low[node])
            if low[node] == index[node]:
                while True:
                    child = stack.pop()
                    comp[child] = total
                    if child == node:
                        break
                total += 1
    return comp, total


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--disc", required=True)
    parser.add_argument("--survey", required=True)
    parser.add_argument("--map", type=int, action="append")
    args = parser.parse_args()
    world = World(args.disc)
    graph = Graph(world, args.survey)
    print("%d nodes, %d steps" % (len(graph.nodes), sum(map(len, graph.steps))))
    for a in sorted(world.maps):
        print("map %03d joined to" % a, ", ".join("%03d (%d)" % (b, n) for (c, b), n in sorted(graph.seams.items()) if c == a),
              " links without a seam:", [b for b in sorted(world.maps[a].links()) if b in world.maps and not graph.seams[(a, b)]])


if __name__ == "__main__":
    main()
