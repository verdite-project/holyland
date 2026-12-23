"""Tones, made and looked for in the sound output"""
import math
import wave
from array import array
from pathlib import Path

LOUD = 500  # of 32767: a tone's height that counts as heard
WINDOW_S = 0.05


def write_wav(path: Path, hz: int, seconds: float, rate: int = 24000) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    samples = array("h", (round(6000 * math.sin(2 * math.pi * hz * i / rate)) for i in range(round(seconds * rate))))
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        out.writeframes(samples.tobytes())


def seconds_heard(path: Path, hz: int) -> float:
    """For how long a stereo file has the tone, on the left"""
    with wave.open(str(path), "rb") as given:
        rate, left = given.getframerate(), array("h", given.readframes(given.getnframes()))[::2]
    size = round(WINDOW_S * rate)
    turns = [(math.cos(2 * math.pi * hz * i / rate), math.sin(2 * math.pi * hz * i / rate)) for i in range(size)]
    heard = 0
    for at in range(0, len(left) - size + 1, size):
        across = sum(left[at + i] * c for i, (c, _) in enumerate(turns))
        down = sum(left[at + i] * s for i, (_, s) in enumerate(turns))
        heard += 2 * math.hypot(across, down) / size > LOUD
    return heard * WINDOW_S
