"""Tests for tools/contact_sheet.py. They need no game data."""

import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import contact_sheet  # noqa: E402


class ContactSheetTests(unittest.TestCase):
    def test_pictures_are_placed_in_frame_order(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            for frame, pixel in ((2, b"\1\1\1"), (10, b"\2\2\2"), (100, b"\n\n\n")):
                (Path(temp) / f"frame.{frame}.ppm").write_bytes(b"P6\n1 1\n255\n" + pixel)
            out = Path(temp) / "sheet.png"
            self.assertEqual(contact_sheet.main([temp, str(out), "2"]), 0)
            data = out.read_bytes()
        self.assertEqual(struct.unpack(">II", data[16:24]), (2, 2))
        size, = struct.unpack(">I", data[33:37])
        self.assertEqual(zlib.decompress(data[41:41 + size]), b"\0\1\1\1\2\2\2" + b"\0\n\n\n\0\0\0")


if __name__ == "__main__":
    unittest.main()
