#!/usr/bin/env python3
"""The Verdite Project's startup screen (shown before the disc's logos: patches/game/ui.patch, ui/title.c) as the
game's own texture file: game/verdite_splash.png into game/verdite_splash.tm2, which the build puts in the program.

    python3 tools/verdite_splash.py

Both are committed; run it again only to change the picture. Needs Pillow. The picture is 512 x 256, the size of the
Agetec logo's (title/logo2.tm2), and becomes 256 colours of 5 bits a channel, as the FromSoftware logo's are
(title/logo.tm2), so the three look alike. It is drawn 512 x 256 on the title's 640 x 448 screen: on a 4:3 screen a
texel is 14/15 as wide as it is tall, which the PNG already allows for.

The file is as the disc's title/*.tm2: a 32-byte header (TextureHeader: where the next file is, the pixels' size, TEX0
at 0x10), the colour indices, then 256 colours in the order the GS keeps them (CSM1)."""
import struct
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
PICTURE = ROOT / "game/verdite_splash.png"
TEXTURE = ROOT / "game/verdite_splash.tm2"

WIDTH, HEIGHT = 512, 256
COLOURS = 256
OPAQUE = 0x80  # (the GS's alpha)
HEADER_BYTES = 0x20
# TEX0: the pixels at the Agetec logo's place in GS memory (each is sent again as it is drawn), the colours at one no
# texture of the title's has: the GS loads colours only when their place is not the last one it loaded (CLD 4)
PIXELS_AT, COLOURS_AT = 0x2F40, 0x3B64
PSMT8, BUFFER_WIDTH, CLUT_LOAD = 0x13, WIDTH // 64, 4


def tex0():
    return (PIXELS_AT | BUFFER_WIDTH << 14 | PSMT8 << 20 | (WIDTH.bit_length() - 1) << 26 |
            (HEIGHT.bit_length() - 1) << 30 | COLOURS_AT << 37 | CLUT_LOAD << 61)


def csm1(i):
    """where the GS keeps colour i: entries 8-15 and 16-23 of each 32 swapped"""
    return (i & ~0x18) | (i & 0x08) << 1 | (i & 0x10) >> 1


def main() -> int:
    picture = Image.open(PICTURE).convert("RGB")
    if picture.size != (WIDTH, HEIGHT):
        print(f"{PICTURE}: {picture.width} x {picture.height}, not {WIDTH} x {HEIGHT}", file=sys.stderr)
        return 1
    picture = picture.point(lambda v: v & 0xF8).quantize(COLOURS, method=Image.Quantize.MEDIANCUT,
                                                         dither=Image.Dither.NONE)
    palette = bytes(picture.getpalette("RGB")).ljust(COLOURS * 3, b"\0")
    colours = bytearray(COLOURS * 4)
    for i in range(COLOURS):
        colours[csm1(i) * 4:csm1(i) * 4 + 4] = palette[i * 3:i * 3 + 3] + bytes([OPAQUE])
    pixels = picture.tobytes()
    size = HEADER_BYTES + len(pixels) + len(colours)
    TEXTURE.write_bytes(struct.pack("<4I2Q", size, len(pixels), 1, 0, tex0(), 0x260) + pixels + colours)
    print(f"{TEXTURE}: {size} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
