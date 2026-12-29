#!/usr/bin/env python3
"""The program's icon, from Holyland's own logo (port/ui/art/holyland.png): its H, set upright, in pale iron over a dark
ground with an amber glow. Writes packaging/shared/holyland.png (256 x 256), holyland.ico (16 to 256) and holyland.bmp
(128 x 128, 24-bit: the window's icon, built into the program). Nothing of the game's is in it. Needs Pillow."""
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
SHARED = ROOT / "packaging/shared"
SIZE = 1024  # drawn at this size, then scaled down
# round the H in the logo (1383 x 484), cutting it from the O it touches
H_OUTLINE = [(0, 0), (150, 0), (166, 88), (207, 104), (197, 200), (176, 372), (150, 484), (0, 484)]
LEAN = 0.145  # the H leans right by this much of its height
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]
SMALL = 32  # up to this size the letter fills more of the square, and is wider

TOP, BOTTOM = (236, 226, 206), (150, 134, 112)
GROUND, GLOW = (14, 11, 10), (176, 96, 34)


def letter(height: int, widen: float) -> Image.Image:
    """The H's alpha, upright, cropped to what is drawn"""
    logo = Image.open(ROOT / "port/ui/art/holyland.png").convert("RGBA").getchannel("A")
    outline = Image.new("L", logo.size, 0)
    ImageDraw.Draw(outline).polygon(H_OUTLINE, fill=255)
    h = ImageChops.multiply(logo, outline)
    h = h.crop(h.getbbox())
    pad = round(h.height * LEAN)
    wide = Image.new("L", (h.width + 2 * pad, h.height), 0)
    wide.paste(h, (pad, 0))
    scale = 4  # (sheared large, so its edges stay clean)
    wide = wide.resize((wide.width * scale, wide.height * scale), Image.Resampling.LANCZOS)
    middle = wide.height / 2
    wide = wide.transform(wide.size, Image.Transform.AFFINE, (1, -LEAN, LEAN * middle, 0, 1, 0),
                          Image.Resampling.BICUBIC)
    wide = wide.crop(wide.getbbox())
    return wide.resize((round(wide.width * height / wide.height * widen), height), Image.Resampling.LANCZOS)


def gradient(top: tuple, bottom: tuple) -> Image.Image:
    ramp = Image.linear_gradient("L").resize((SIZE, SIZE))
    return Image.composite(Image.new("RGB", (SIZE, SIZE), bottom), Image.new("RGB", (SIZE, SIZE), top), ramp)


def icon(fill: float, widen: float) -> Image.Image:
    """The icon at SIZE, its letter `fill` of the height and `widen` times as wide"""
    h = letter(round(SIZE * fill), widen)
    mask = Image.new("L", (SIZE, SIZE), 0)
    mask.paste(h, ((SIZE - h.width) // 2, (SIZE - h.height) // 2))
    glow = mask.filter(ImageFilter.GaussianBlur(SIZE * 0.11)).point(lambda a: min(255, round(a * 1.1)))
    picture = Image.composite(Image.new("RGB", (SIZE, SIZE), GLOW), Image.new("RGB", (SIZE, SIZE), GROUND), glow)
    shadow = mask.filter(ImageFilter.GaussianBlur(SIZE * 0.012))
    picture = Image.composite(Image.new("RGB", (SIZE, SIZE), GROUND), picture, shadow)
    picture = Image.composite(gradient(TOP, BOTTOM), picture, mask)
    corners = Image.new("L", (SIZE, SIZE), 0)
    ImageDraw.Draw(corners).rounded_rectangle((0, 0, SIZE - 1, SIZE - 1), SIZE * 0.14, fill=255)
    picture.putalpha(corners)
    return picture


def main() -> None:
    large, small = icon(0.86, 1.0), icon(0.94, 1.45)
    sized = {n: (small if n <= SMALL else large).resize((n, n), Image.Resampling.LANCZOS) for n in ICO_SIZES}
    sized[256].save(SHARED / "holyland.png", optimize=True)
    sized[256].save(SHARED / "holyland.ico", sizes=[(n, n) for n in ICO_SIZES],
                    append_images=[sized[n] for n in ICO_SIZES if n != 256])
    flat = Image.new("RGB", (128, 128), GROUND)  # (no alpha in it: the corners are the ground's colour)
    flat.paste(sized[128], (0, 0), sized[128])
    flat.save(SHARED / "holyland.bmp")


if __name__ == "__main__":
    main()
