#!/usr/bin/env python3
"""The mods' scripts in the game itself (docs/port/MODS.md), headless: the mods of tests/scripts and the example with a script,
played by the .pads beside them, and what they have to log.

    tools/scripts_test.py [--exe out/linux-clang/kf4] [--disc ISO] [--keep DIR]

The disc comes from --disc or KF4_DISC. Exits 77 (skipped) when libverdot is not beside the program. Under a minute.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import NamedTuple

import picture
import tone

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "tests" / "scripts"


class Run(NamedTuple):
    frames: int  # vblanks to play
    mods: dict   # those that are on, with their settings
    shown: list  # what the log has to show, in order


# the game's pictures at these vblanks: the title at first, and after the game's end; a mod's picture whole, its half, none
SHOTS = {"titled": (300, 2300), "whole_game": (300, 4500), "screens": (2060, 2220, 2350)}

# by the name of the .pad
RUNS = {
    "talk": Run(2700, {"talk": {}}, [r"test: loaded", r"ok: heading", r"ok: no such script", r"ok: the third choice", r"test: said"]),
    "errand": Run(3300, {"errand": {"wanted": 1}, "to_the_old_man": {}},
                  [r"took the errand, gold 0", r"test: paid 300"]),
    "old_smith": Run(3600, {"old_smith": {}, "to_the_smith": {}},
                     [r"smith is there, takes orders true", r"used old_smith/smith", r"hammer 1, sword 0, gold 0",
                      r"hammer 0, sword 0, gold 300", r"hammer 0, sword 1, gold 50"]),
    "many_magics": Run(2500, {"many_magics": {}},
                       [r"test: Spell 39, launched true, mp 200", r"staff true", r"cast many_magics/spell_38, mp 162"]),
    "strange_lights": Run(2900, {"strange_lights": {}, "to_the_lights": {}}, [
        r"rod 1, Cold Fire", r"test: fire true", r"test: star true", r"test: the game's true", r"test: soul true"]),
    "summoner": Run(3700, {"summoner": {}}, [
        r"none false, in play already false", r"it died", r"dead, called true", r"it came with (\d+) of \1 hp, [23]\.\d m away", r"it died",
        r"once more true", r"it came with"]),
    "mover": Run(3700, {"mover": {}}, [
        r"up 2\.0 m, the player off by 0\.0\d m", r"turned 90", r"twice as large \(2\.0, 2\.0, 2\.0\)", r"hidden true, the player fell true",
        r"again true, turned 10 160", r"motion true, none of number 8 true", r"plays on true", r"let go true, broken true",
        r"gone true, a stone does not break true"]),
    "ferry": Run(4000, {"ferry": {}, "to_the_ferry": {}}, [r"the player on it true", r"back within 0\.0 m"]),
    "restless": Run(3700, {"restless": {}, "killer": {}}, [
        r"it came", r"it died", r"it came again, behind the player true", r"it died", r"still dead true"]),
    "learned": Run(3800, {"learner": {}}, [
        r"unlearned 0, held false", r"taught true true, level 1", r"held true, one for the menu false", r"cast learner/ember, mp",
        r"forgotten true, held 0, one of the game's false"]),
    "wearer": Run(2300, {"wearer": {}}, [
        r"not carried false, not worn false", r"on true true", r"wearer/cap is put on, worn true", r"helm 'wearer/cap' for ''",
        r"weapon 'wearer/blade' for ''", r"wearer/cap is taken off, worn false", r"helm 'wearer/hood' for 'wearer/cap'",
        r"wearing the hood true, the cap false, weapon wearer/blade", r"off true true, weapon ''", r"helm '' for 'wearer/hood'",
        r"weapon '' for 'wearer/blade'", r"poison for 20 s, slowness 1, curse 0", r"it hurt true, 18 s left, slowness is over true",
        r"cured true, hurts no more true"]),
    "living_gear": Run(2000, {"living_gear": {}, "to_the_gear": {}}, [
        r"pace 1\.5, the curse lasts 3 s", r"pace 1\.0, ring false, still in hand 'living_gear/grudge'"]),
    "sounds": Run(2400, {"sounds": {}}, []),
    "film": Run(2700, {"film": {}}, [r"test: filming true, moved 0\.00", r"test: filming false, walked true"]),
    "whole_game": Run(4600, {"whole_game": {}, "to_the_keeper": {}}, [
        r"map 70, The Gatehouse", r"filming true", r"sword 1, herbs 3", r"map 71, The Undercroft", r"leapt 3\.[0-6]\d, down again true", r"has the ember", r"map 72, The Walled Garden",
        r"used whole_game/keeper"]),
    "moves": Run(2700, {"moves": {}, "light_feet": {}}, [
        r"test: pace 1\.00", r"on the ground true", r"walked (1\.[5-9]|2).*ratio (1\.[5-9]|2)", r"pushed (1\.[5-9]|2\.[0-2])",
        r"leapt 0\.[78]\d, in the air true, down again true, moved 0\.0"]),
    "screens": Run(2700, {"screens": {}}, [r"test: no such file false", r"test: shown true", r"test: hidden"]),
    "menu": Run(3000, {"menu": {}}, [
        r"a second menu gets ''", r"pressed up down left right accept, frames [01]$", r"goes on true", r"moved 0\.00"]),
    "titled": Run(2400, {"titled": {}}, [r"test: the end"]),
    "asks": Run(3700, {"asks": {}}, [
        r"test: map 99", r"entering true, no map 900 true", r"player hit for 2 by an enemy false", r"test: map 2,",
        r"weapon true", r"held true 1", r"using true", r"about to use 6, used up true", r"used 6, have 2, hp 150",
        r"68 objects, 2 signs, open false", r"appeared kind 0", r"hurting by_weapon true magic ''", r"hit for 1$",
        r"hit for 90", r"killed 9", r"casting 1 for 5 of 90", r"cast 1, mp 83", r"warping true", r"map 0, heading 0",
        r"appeared kind 107", r"used a person 107 who talks true", r"they were told 1", r"used a person 107 who talks true"]),
}


def play(exe, disc, name, keep):
    run, data = RUNS[name], Path(keep) / name
    mods = data / "mods"
    mods.mkdir(parents=True, exist_ok=True)
    for mod in run.mods:
        source = TESTS / mod if (TESTS / mod).is_dir() else ROOT / "modding" / "examples" / mod
        shutil.copytree(source, mods / mod, dirs_exist_ok=True)
    if name == "sounds":
        tone.write_wav(mods / "sounds/music/hum.wav", hz=3000, seconds=0.2)
        shutil.copy(ROOT / "third_party/verdot/sound/tests/tone.ogg", mods / "sounds/bell.ogg")
    if name == "screens":
        picture.write_red(mods / "screens/red.png", 640, 480)
    if name == "titled":
        picture.write_red(mods / "titled/title.png", 64, 48)
        tone.write_wav(mods / "titled/hum.wav", hz=3000, seconds=0.2)
    (data / "settings.json").write_text(json.dumps({"mod_list": {
        mod: {"on": True, "settings": settings} for mod, settings in run.mods.items()}}))
    done = subprocess.run(
        [exe, "--disc", disc, "--fast", "--headless", "--frames", str(run.frames), "--clock", "2026-01-01T12:00:00", "--saves",
         "none", "--dump-frames", ",".join(map(str, SHOTS.get(name, ()))), "--dump-dir", data, "--no-audio", "--audio-dump", data / "sound.wav", "--mods", mods, "--input", TESTS / f"{name}.pad"],
        cwd=exe.parent, env=os.environ | {"KF4_READ_SETTINGS": "1", "KF4_DATA_DIR": str(data)}, stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT, text=True, errors="replace", timeout=300)
    (data / "log.txt").write_text(done.stdout)
    return done


def problems_with_sounds(heard):
    """The mod's music and its sound, in the output for as long as they should be"""
    seconds = {"music": (tone.seconds_heard(heard, 3000), 3.8, 4.8), "sound": (tone.seconds_heard(heard, 441), 0.4, 0.8)}
    return [f"the {what} was heard for {time:.2f} s" for what, (time, least, most) in seconds.items() if not least <= time <= most]


def problems_with_title(done, data):
    """The mod's picture and music at the title, which comes in time only without the logos, the opening movie and the ending's"""
    found = [line for line in (r'title\.json: "skip" is a list',) if not re.search(line, done.stdout)]
    for shot in SHOTS["titled"]:
        file = data / f"frame_{shot:06}.png"
        red, green, _ = picture.mean_colour(file) if file.exists() else (0, 0, 0)
        if not (red > 150 and green < 60):
            found.append(f"the picture at {shot} has {red:.0f} of red and {green:.0f} of green")
    seconds = tone.seconds_heard(data / "sound.wav", 3000)
    return found + ([] if seconds > 5 else [f"the title's music was heard for {seconds:.2f} s"])


def problems_with_return(data):
    """After its end the game is at the mod's title again, with the same picture as at first"""
    first, last = (picture.mean_colour(data / f"frame_{shot:06}.png") for shot in SHOTS["whole_game"])
    is_the_same = min(first) > 5 and all(abs(a - b) < 3 for a, b in zip(first, last))
    return [] if is_the_same else [f"the last picture's mean colour is {last}, the title's {first}"]


def problems_with_screens(data):
    """A red picture over all of the screen, then its left half, then none"""
    whole, half, none = (picture.mean_colour(data / f"frame_{shot:06}.png")[0] for shot in SHOTS["screens"])
    is_right = whole > 200 and abs(half - (whole + none) / 2) < 25 and none < 120
    return [] if is_right else [f"red was {whole:.0f}, {half:.0f}, {none:.0f}"]


def problems_of(done, wanted):
    lines = [line for line in done.stdout.splitlines() if line.startswith("[verdot]")]
    found = [f"it ended with {done.returncode}"] if done.returncode else []
    found += [line for line in lines if "FAILED" in line or re.search(r"\.gd:\d+", line)]
    at = 0
    for line in wanted:
        after = next((i for i in range(at, len(lines)) if re.search(line, lines[i])), None)
        if after is None:
            found.append(f"no line has {line}" + (", or not in its turn" if any(re.search(line, x) for x in lines) else ""))
        else:
            at = after + 1
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", type=Path, default=ROOT / "out" / "linux-clang" / "kf4")
    parser.add_argument("--disc", default=os.environ.get("KF4_DISC"))
    parser.add_argument("--keep", help="a folder for the logs (default: thrown away)")
    parser.add_argument("--only", choices=list(RUNS), action="append", help="these runs alone, while working on one")
    args = parser.parse_args()
    if not args.disc:
        sys.exit("scripts_test: give --disc, or set KF4_DISC")
    exe = args.exe.resolve()
    if not any(exe.parent.rglob("*verdot*.so")) and not any(exe.parent.rglob("*verdot*.dll")):
        print("scripts_test: no libverdot beside the program")
        return 77
    failed = False
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(2) as pool:
        runs = {name: pool.submit(play, exe, args.disc, name, args.keep or folder) for name in args.only or RUNS}
        for name, run in runs.items():
            found = problems_of(run.result(), RUNS[name].shown)
            if name == "sounds":
                found += problems_with_sounds(Path(args.keep or folder) / name / "sound.wav")
            if name == "titled":
                found += problems_with_title(run.result(), Path(args.keep or folder) / name)
            if name == "whole_game":
                found += problems_with_return(Path(args.keep or folder) / name)
            if name == "screens":
                found += problems_with_screens(Path(args.keep or folder) / name)
            failed |= bool(found)
            print(f"{'FAIL' if found else 'ok  '} {name}", *found, sep="\n     " if found else "")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
