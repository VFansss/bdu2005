"""Join the PPM frames of `build.py run headless` into one PNG, to look at a whole run at once.

  py tools/contact_sheet.py work/frames work/sheet.png [columns]

The pictures come from the game: keep them in work/.
"""

from __future__ import annotations

import re
import struct
import sys
import zlib
from pathlib import Path


def read_ppm(path: Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    match = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", data)
    if not match:
        raise ValueError(f"{path} is not a binary PPM")
    return int(match[1]), int(match[2]), data[match.end():]


def png(width: int, height: int, rows: list[bytes]) -> bytes:
    def chunk(kind: bytes, body: bytes) -> bytes:
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    pixels = zlib.compress(b"".join(b"\0" + row for row in rows))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", pixels) + chunk(b"IEND", b"")


def sheet(images: list[tuple[int, int, bytes]], columns: int) -> bytes:
    """Every image has the size of the first one."""
    width, height, _ = images[0]
    rows: list[bytes] = []
    for at in range(0, len(images), columns):
        line = images[at:at + columns]
        for y in range(height):
            row = b"".join(pixels[y * width * 3:(y + 1) * width * 3] for _, _, pixels in line)
            rows.append(row.ljust(width * columns * 3, b"\0"))
    return png(width * columns, len(rows), rows)


def main(argv: list[str]) -> int:
    if len(argv) not in (2, 3):
        print(__doc__, file=sys.stderr)
        return 2
    paths = sorted(Path(argv[0]).glob("*.ppm"), key=lambda p: int(p.suffixes[0][1:]))
    if not paths:
        print(f"no .ppm in {argv[0]}", file=sys.stderr)
        return 1
    Path(argv[1]).write_bytes(sheet([read_ppm(p) for p in paths], int(argv[2]) if len(argv) == 3 else 4))
    print(f"{argv[1]}: {', '.join(p.suffixes[0][1:] for p in paths)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
