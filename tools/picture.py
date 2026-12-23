"""PNG files for the tests: one of a single red, and the mean colour of one the game wrote (8-bit RGB or RGBA)"""
import struct
import zlib
from pathlib import Path


def write_red(file: Path, width: int, height: int) -> None:
    def part(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = (b"\0" + b"\xe0\x10\x10" * width) * height
    file.write_bytes(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b""))


def mean_colour(file: Path) -> tuple[float, float, float]:
    data, at, packed, width, height, each = file.read_bytes(), 8, b"", 0, 0, 3
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        if kind == b"IHDR":
            width, height, depth, colours = struct.unpack(">IIBB", data[at + 8:at + 18])
            assert depth == 8 and colours in (2, 6)
            each = 3 if colours == 2 else 4
        elif kind == b"IDAT":
            packed += data[at + 8:at + 8 + size]
        at += size + 12
    lines, row, before = zlib.decompress(packed), width * each, bytearray(width * each)
    sums = [0, 0, 0]
    for y in range(height):
        start = y * (row + 1)
        filter_kind, line = lines[start], bytearray(lines[start + 1:start + 1 + row])
        if filter_kind:
            for i in range(row):
                left, up, corner = (line[i - each], before[i], before[i - each]) if i >= each else (0, before[i], 0)
                line[i] = (line[i] + _foretold(filter_kind, left, up, corner)) & 0xff
        for colour in range(3):
            sums[colour] += sum(line[colour::each])
        before = line
    return tuple(total / (width * height) for total in sums)


def _foretold(kind: int, left: int, up: int, corner: int) -> int:
    if kind < 4:
        return (0, left, up, (left + up) // 2)[kind]
    return min((left, up, corner), key=lambda one: abs(left + up - corner - one))
