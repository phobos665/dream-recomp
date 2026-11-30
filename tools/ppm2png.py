#!/usr/bin/env python3
"""Convert the launcher's PPM screenshots to PNG, with nothing but the standard library.

    python3 tools/ppm2png.py screenshot-000.ppm [more.ppm ...]

Each FILE.ppm is written next to itself as FILE.png. Only the binary RGB form (P6, maxval 255) the
launcher writes is handled.
"""

from __future__ import annotations

import struct
import sys
import zlib
from pathlib import Path


def read_ppm(data: bytes) -> tuple[int, int, bytes]:
    # Header: "P6", width, height, maxval, separated by whitespace, then one whitespace byte.
    fields: list[bytes] = []
    pos = 0
    while len(fields) < 4:
        while data[pos : pos + 1].isspace():
            pos += 1
        if data[pos : pos + 1] == b"#":  # comment to end of line
            pos = data.index(b"\n", pos) + 1
            continue
        start = pos
        while not data[pos : pos + 1].isspace():
            pos += 1
        fields.append(data[start:pos])
    if fields[0] != b"P6" or fields[3] != b"255":
        raise ValueError("not a binary 8-bit RGB PPM (P6, maxval 255)")
    w, h = int(fields[1]), int(fields[2])
    pixels = data[pos + 1 : pos + 1 + w * h * 3]
    if len(pixels) != w * h * 3:
        raise ValueError("PPM is shorter than its header says")
    return w, h, pixels


def png_bytes(w: int, h: int, rgb: bytes) -> bytes:
    def chunk(kind: bytes, body: bytes) -> bytes:
        return (struct.pack(">I", len(body)) + kind + body
                + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))

    rows = b"".join(b"\x00" + rgb[y * w * 3 : (y + 1) * w * 3] for y in range(h))
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows))
            + chunk(b"IEND", b""))


def main(argv: list[str]) -> int:
    if not argv:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    status = 0
    for name in argv:
        src = Path(name)
        try:
            w, h, rgb = read_ppm(src.read_bytes())
        except (OSError, ValueError) as e:
            print(f"{src}: {e}", file=sys.stderr)
            status = 1
            continue
        dst = src.with_suffix(".png")
        dst.write_bytes(png_bytes(w, h, rgb))
        print(f"{dst} ({w}x{h})")
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
