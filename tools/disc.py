"""Read the player's ISO: disc ID and extraction. Stdlib only, never writes to the ISO."""

from __future__ import annotations

import struct
from pathlib import Path
from typing import BinaryIO, Iterator

DISC_ID = "ULUS-10016"
SECTOR = 2048


def _read(source: BinaryIO, sector: int, size: int) -> bytes:
    source.seek(sector * SECTOR)
    data = source.read(size)
    if len(data) != size:
        raise ValueError("truncated ISO")
    return data


def _entries(source: BinaryIO, sector: int, size: int, parent: str = "") -> Iterator[tuple[str, int, int]]:
    """(path, sector, size) of every file below one ISO 9660 folder."""
    data = _read(source, sector, size)
    at = 0
    while at < size:
        length = data[at]
        if length == 0:  # records never cross a sector: the rest of this one is empty
            at = (at // SECTOR + 1) * SECTOR
            continue
        record = data[at:at + length]
        at += length
        raw = record[33:33 + record[32]]
        if raw in (b"\0", b"\1"):  # the folder itself and its parent
            continue
        name = raw.decode("ascii").partition(";")[0]
        if name in ("", ".", "..") or any(c in name for c in "/\\:"):
            raise ValueError(f"unsafe name in the ISO: {name!r}")
        first, = struct.unpack_from("<I", record, 2)
        count, = struct.unpack_from("<I", record, 10)
        if record[25] & 2:
            yield from _entries(source, first, count, f"{parent}{name}/")
        else:
            yield parent + name, first, count


def files(source: BinaryIO) -> list[tuple[str, int, int]]:
    volume = _read(source, 16, SECTOR)
    if volume[1:6] != b"CD001":
        raise ValueError("not an ISO 9660 image")
    return list(_entries(source, *struct.unpack_from("<I", volume, 158), *struct.unpack_from("<I", volume, 166)))


def disc_id(iso: Path) -> str:
    """For example ULUS-10016, from UMD_DATA.BIN. Empty when this is not a PSP disc."""
    try:
        with iso.open("rb") as source:
            for path, sector, size in files(source):
                if path == "UMD_DATA.BIN":
                    return _read(source, sector, size).partition(b"|")[0].decode("ascii")
    except (ValueError, struct.error, UnicodeDecodeError):
        pass
    return ""


def extract(iso: Path, folder: Path) -> int:
    """Write every file below `folder`. Returns how many."""
    with iso.open("rb") as source:
        found = files(source)
        for path, sector, size in found:
            target = folder / path
            target.parent.mkdir(parents=True, exist_ok=True)
            source.seek(sector * SECTOR)
            with target.open("wb") as out:
                while size > 0:
                    chunk = source.read(min(size, 1 << 20))
                    if not chunk:
                        raise ValueError(f"truncated ISO at {path}")
                    out.write(chunk)
                    size -= len(chunk)
    return len(found)
