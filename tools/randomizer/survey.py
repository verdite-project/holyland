#!/usr/bin/env python3
"""Flood every map with the game's own collision (game/world_survey.h), several at once.

    python3 tools/randomizer/survey.py --exe out/linux-clang/kf4 --disc <image.iso> --out out/world-survey [--map 99] [--jobs 8]
"""
import argparse
import concurrent.futures
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from disc_world import World  # noqa: E402

SECONDS_LIMIT = 300


def survey(exe, disc, folder, number):
    path = os.path.join(folder, "%03d.txt" % number)
    data = os.path.join(folder, "data-%03d" % number)
    os.makedirs(data, exist_ok=True)
    environment = dict(os.environ, KF4_DATA_DIR=data, KF4_WORLD_SURVEY=path, KF4_WORLD_SURVEY_MAP=str(number))
    command = [exe, "--disc", disc, "--headless", "--no-audio", "--saves", "none", "--input", os.path.join(REPO, "tests/newgame.pad"),
               "--teleport", str(number), "--invincible"]
    with open(path + ".log", "w") as log:
        try:
            code = subprocess.run(command, env=environment, stdout=log, stderr=log, timeout=SECONDS_LIMIT).returncode
        except subprocess.TimeoutExpired:
            code = "timeout"
    with open(path + ".log") as log:
        last = [line for line in log if line.startswith("world survey")]
    return number, code, last[-1].strip() if last else "nothing found"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--disc", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--map", type=int, action="append")
    parser.add_argument("--jobs", type=int, default=8)
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    numbers = args.map or sorted(World(args.disc).maps)
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for number, code, text in pool.map(lambda n: survey(args.exe, args.disc, args.out, n), numbers):
            print("map %03d: %s %s" % (number, "ok" if code == 0 else code, text), flush=True)
            failed += code != 0
    sys.exit(failed != 0)


if __name__ == "__main__":
    main()
