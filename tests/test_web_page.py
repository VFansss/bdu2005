"""Tests for the web page: they read its files, without a browser."""

import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

import build  # noqa: E402, F401: also makes tools/ importable
import disc  # noqa: E402

WEB = ROOT / "web"


class WebPageTests(unittest.TestCase):
    def setUp(self) -> None:
        self.html = (WEB / "index.html").read_text(encoding="utf-8")
        self.script = (WEB / "app.js").read_text(encoding="utf-8")

    def test_every_element_the_script_uses_exists(self) -> None:
        ids = set(re.findall(r'\bid="([^"]+)"', self.html))
        self.assertLessEqual(set(re.findall(r'\$\("([^"]+)"\)', self.script)), ids)

    def test_every_file_of_the_page_reaches_the_site(self) -> None:
        available = {p.name for p in WEB.iterdir()} | set(build.WEB_FROM_HELL2K) | {"bdu2k5.js", "controls.json"}
        used = re.findall(r'(?:src|href)="([^"#]+)"', self.html) + re.findall(r'"([\w-]+\.js)"', self.script)
        self.assertLessEqual(set(used), available)
        self.assertFalse([u for u in used if "/" in u], "the site also works in a subfolder")

    def test_texts_are_never_read_as_markup(self) -> None:
        self.assertNotRegex(self.script, r"innerHTML|outerHTML|insertAdjacentHTML|document\.write")

    def test_same_edition_as_the_build_script(self) -> None:
        self.assertIn(f'"{disc.DISC_ID}"', self.script)

    def test_every_function_the_page_calls_is_exported(self) -> None:
        source = (ROOT / "src" / "web" / "main.cpp").read_text(encoding="utf-8")
        exported = set(re.findall(r"EMSCRIPTEN_KEEPALIVE [\w *]+?(bdu_\w+)\(", source))
        self.assertEqual(set(re.findall(r"Module\._(bdu_\w+)", self.script)), exported)
        called = set(re.findall(r"Module\.(on\w+)\(", source))
        self.assertLessEqual(called, set(re.findall(r"\b(on\w+)\(", self.script)))


if __name__ == "__main__":
    unittest.main()
