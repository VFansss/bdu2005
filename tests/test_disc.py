"""Tests for tools/disc.py, on a tiny ISO made here. They need no game data."""

import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import disc  # noqa: E402


def record(name: bytes, sector: int, size: int, folder: bool = False) -> bytes:
    body = bytearray(33)
    struct.pack_into("<I", body, 2, sector)
    struct.pack_into("<I", body, 10, size)
    body[25] = 2 if folder else 0
    body[32] = len(name)
    body += name
    body += b"\0" * (len(body) % 2)
    body[0] = len(body)
    return bytes(body)


def make_iso(name: bytes = b"A.BIN;1", content: bytes = b"hello") -> bytes:
    def pad(data: bytes) -> bytes:
        return data.ljust(disc.SECTOR, b"\0")
    dots = record(b"\0", 17, disc.SECTOR, True) + record(b"\1", 17, disc.SECTOR, True)
    umd = b"ULUS-10016|0123456789ABCDEF|0001"
    volume = bytearray(pad(b"\1CD001\1"))
    volume[156:190] = record(b"\0", 17, disc.SECTOR, True)
    return b"".join([
        b"\0" * 16 * disc.SECTOR, bytes(volume),
        pad(dots + record(b"UMD_DATA.BIN", 19, len(umd)) + record(b"DIR", 18, disc.SECTOR, True)),
        pad(dots + record(name, 20, len(content))), pad(umd), pad(content)])


class DiscTests(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.iso = self.folder / "game.iso"

    def test_id_and_extraction(self) -> None:
        self.iso.write_bytes(make_iso())
        self.assertEqual(disc.disc_id(self.iso), disc.DISC_ID)
        self.assertEqual(disc.extract(self.iso, self.folder / "out"), 2)
        self.assertEqual((self.folder / "out/DIR/A.BIN").read_bytes(), b"hello")

    def test_other_files_have_no_id(self) -> None:
        for data in (b"", b"not an iso" * 10000):
            self.iso.write_bytes(data)
            self.assertEqual(disc.disc_id(self.iso), "")

    def test_names_cannot_leave_the_folder(self) -> None:
        self.iso.write_bytes(make_iso(name=b"../EVIL"))
        with self.assertRaises(ValueError):
            disc.extract(self.iso, self.folder / "out")


if __name__ == "__main__":
    unittest.main()
