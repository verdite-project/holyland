#!/usr/bin/env python3
"""Plays a randomized game on every map and has the game hand out all its items (game/item_check.h): each place has to
give what the save's list says, and every item has to have a model to be seen with.

    python3 tools/randomizer/check_items.py --exe out/linux-clang/kf4 --disc <image.iso> --out out/item-check [--seed X] [--map 99]
"""
import argparse
import concurrent.futures
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from disc_world import World  # noqa: E402

SECONDS_LIMIT = 120
LISTED = re.compile(r"randomizer: map (\d+) at 0x([0-9A-F]+): item (\d+), was (\d+)")


def check(args, world, number):
    """what was wrong, and how many places gave what they should"""
    path = os.path.join(args.out, "%03d.txt" % number)
    data = os.path.join(args.out, "data-%03d" % number)
    os.makedirs(data, exist_ok=True)
    if os.path.exists(path):
        os.remove(path)
    environment = dict(os.environ, KF4_DATA_DIR=data, KF4_ITEM_CHECK=path, KF4_WORLD_SURVEY_MAP=str(number),
                       KF4_RANDOMIZE=args.seed, KF4_RANDOMIZE_LIST="1")
    command = [args.exe, "--disc", args.disc, "--headless", "--fast", "--no-audio", "--saves", "none", "--input",
               os.path.join(REPO, "tests/newgame.pad"), "--teleport", str(number), "--invincible", "--log", path + ".events"]
    with open(path + ".log", "w") as log:
        try:
            subprocess.run(command, env=environment, stdout=log, stderr=log, timeout=SECONDS_LIMIT)
        except subprocess.TimeoutExpired:
            return ["the run did not end"], 0
    if not os.path.exists(path):
        return ["nothing was written"], 0
    with open(path + ".events", errors="replace") as f:
        listed = {int(at, 16): int(item) for m, at, item, _ in LISTED.findall(f.read()) if int(m) == number and int(at, 16)}  # (a shop's are at 0)
    with open(path) as f:
        given = {int(at, 16): (int(item), laid == "1") for _, at, item, laid in map(str.split, f)}
    wrong = ["0x%X holds %s, the list says %d" % (at, given.get(at, ("nothing",))[0], item) for at, item in listed.items()
             if given.get(at, (0,))[0] != item]
    wrong += ["0x%X: %s can't be laid down" % (at, world.item(item)) for at, (item, laid) in given.items() if at in listed and not laid]
    return wrong, len(listed) - len(wrong)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--disc", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--seed", default="KEYSTONE")
    parser.add_argument("--map", type=int, action="append")
    parser.add_argument("--jobs", type=int, default=7)
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    world = World(args.disc)
    numbers = args.map or sorted(world.maps)
    good = bad = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for number, (wrong, right) in zip(numbers, pool.map(lambda n: check(args, world, n), numbers)):
            good, bad = good + right, bad + len(wrong)
            for line in wrong:
                print("map %03d: %s" % (number, line), flush=True)
    print("%d maps: %d places give what the list says, %d do not" % (len(numbers), good, bad))
    sys.exit(bad != 0)


if __name__ == "__main__":
    main()
