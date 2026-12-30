#!/usr/bin/env python3
"""The program's icon in the formats the systems want, from packaging/shared/holyland.svg (Holyland's own Idol of
Sorrow; no model, texture or picture of the game's is in it). Writes packaging/shared/holyland.png (256 x 256),
holyland.ico (16 to 256) and holyland.bmp (128 x 128, 24-bit: the window's icon, built into the program). Needs Pillow,
and ImageMagick (`magick`) with its SVG reader."""
import io
import subprocess
from pathlib import Path

from PIL import Image

SHARED = Path(__file__).resolve().parent.parent / "packaging/shared"
SIZE = 1024  # drawn at this size, then scaled down
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]


def draw() -> Image.Image:
    """The SVG as a picture, SIZE x SIZE"""
    command = ["magick", str(SHARED / "holyland.svg"), "-resize", f"{SIZE}x{SIZE}", "png:-"]
    png = subprocess.run(command, check=True, stdout=subprocess.PIPE).stdout
    return Image.open(io.BytesIO(png)).convert("RGBA")


def main() -> None:
    picture = draw()
    sized = {n: picture.resize((n, n), Image.Resampling.LANCZOS) for n in ICO_SIZES}
    sized[256].save(SHARED / "holyland.png", optimize=True)
    sized[256].save(SHARED / "holyland.ico", sizes=[(n, n) for n in ICO_SIZES],
                    append_images=[sized[n] for n in ICO_SIZES if n != 256])
    sized[128].convert("RGB").save(SHARED / "holyland.bmp")


if __name__ == "__main__":
    main()
