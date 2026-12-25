"""Tests for tools/icons.py and the icons derived from media/logo.svg."""

import struct
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import icons  # noqa: E402


class IconsTests(unittest.TestCase):
    def test_windows_ico_has_all_expected_png_sizes(self) -> None:
        data = icons.WINDOWS_ICO.read_bytes()
        reserved, kind, count = struct.unpack_from("<HHH", data, 0)
        self.assertEqual((reserved, kind, count), (0, 1, len(icons.ICO_SIZES)))
        sizes = []
        for i in range(count):
            w, h, _colors, _res, _planes, bpp, size, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16 * i)
            dim = 256 if w == 0 else w
            self.assertEqual(w, h)
            self.assertEqual(bpp, 32)
            self.assertEqual(data[offset:offset + 8], b"\x89PNG\r\n\x1a\n")
            self.assertGreater(size, 0)
            sizes.append(dim)
        self.assertEqual(tuple(sizes), icons.ICO_SIZES)

    def test_generated_files_match_media_logo_svg(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            tmp_ico = tmp_path / "bomb2k5.ico"
            tmp_android = tmp_path / "drawable"
            with mock.patch.object(icons, "WINDOWS_ICO", tmp_ico), \
                    mock.patch.object(icons, "ANDROID_DRAWABLE", tmp_android):
                icons.generate()
            self.assertEqual(icons.WINDOWS_ICO.read_bytes(), tmp_ico.read_bytes(),
                             "run 'py build.py project icons' after editing media/logo.svg")
            for name in ("logo.xml", "ic_bomb.xml", "ic_bomb_plain.xml"):
                self.assertEqual(
                    (icons.ANDROID_DRAWABLE / name).read_text(encoding="utf-8"),
                    (tmp_android / name).read_text(encoding="utf-8"),
                    f"{name} is out of date: run 'py build.py project icons'",
                )
                ET.parse(icons.ANDROID_DRAWABLE / name)

    def test_windows_rc_references_ico(self) -> None:
        rc = (ROOT / "packaging" / "windows" / "bomb2k5.rc").read_text(encoding="utf-8")
        self.assertIn('"bomb2k5.ico"', rc)


if __name__ == "__main__":
    unittest.main()
