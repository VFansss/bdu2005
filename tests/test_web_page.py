"""Tests for the web page: they read its files, without a browser. Those of saves.js need Node."""

import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

import build  # noqa: E402: also makes tools/ importable
import disc  # noqa: E402

WEB = ROOT / "web"
CONFIG = json.loads((ROOT / "config" / "web-portal.json").read_text(encoding="utf-8"))
RUNTIME = (build.HELL2K_DIR / "web" / "scripts" / "memory_card.js").is_file()


def luminance(color: str) -> float:
    parts = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    red, green, blue = (c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in parts)
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast(a: str, b: str) -> float:
    low, high = sorted((luminance(a), luminance(b)))
    return (high + 0.05) / (low + 0.05)


class WebPageTests(unittest.TestCase):
    def setUp(self) -> None:
        self.html = (WEB / "index.html").read_text(encoding="utf-8")
        self.script = (WEB / "app.js").read_text(encoding="utf-8")

    def test_every_element_the_scripts_use_exists(self) -> None:
        ids = re.findall(r'\bid="([^"]+)"', self.html)
        self.assertEqual(len(ids), len(set(ids)), "an id is there twice")
        used = set(re.findall(r'\$\("([^"]+)"\)', self.script)) | set(re.findall(r'"((?:tm|opt)-[a-z-]+)"', self.script))
        used |= set(re.findall(r'(?:aria-controls|aria-labelledby|aria-describedby)="([^"]+)"', self.html))
        used |= set(re.findall(r'href="#([^"]+)"', self.html))
        self.assertLessEqual(used, set(ids))

    def test_the_theme_is_the_same_everywhere(self) -> None:
        """web/themes/lab.css, the Android app and DESIGN.md describe one theme."""
        theme = (WEB / "themes" / "lab.css").read_text(encoding="utf-8").lower()
        look = (ROOT / "android/app/src/main/java/org/bomb2k5/app/Look.java").read_text(encoding="utf-8")
        design = (ROOT / "DESIGN.md").read_text(encoding="utf-8")
        listed = dict(re.findall(r'^  ([\w-]+): "(#[0-9a-f]{6})"$', design, re.MULTILINE))
        self.assertGreater(len(listed), 20)
        for name, color in listed.items():
            self.assertIn(color, theme, f"{name} of DESIGN.md")
        css = dict(re.findall(r"--([\w-]+): (#[0-9a-f]{6});", theme.split("}")[0]))
        java = {name: "#" + color for name, color in re.findall(r"\b([A-Z_0-9]+) = 0xff([0-9a-f]{6})", look)}
        same = {"PAGE": "bg", "PANEL": "panel", "PANEL_ALT": "panel-alt", "WELL": "well", "TAB": "tab", "TEXT": "text", "TEXT_2": "text-2",
                "MUTED": "muted", "BORDER": "border", "RULE": "rule", "ACCENT": "accent", "ACCENT_INK": "accent-ink", "LCD": "lcd",
                "LCD_INK": "lcd-ink", "BEZEL": "bezel", "OK": "ok", "ERROR": "err", "TUBE": "tube", "TUBE_DARK": "tube-dark", "TUBE_LIGHT": "tube-light"}
        self.assertEqual({name: java[name] for name in same}, {name: css[key] for name, key in same.items()})

    def test_the_language_of_the_labels(self) -> None:
        for svg in re.findall(r"<svg[^>]*>", self.html):
            self.assertIn('aria-hidden="true"', svg)

    @unittest.skipUnless(RUNTIME, "hell2k is not checked out")
    def test_the_site_is_complete_and_filled_in(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            build.stage_page(Path(temp))
            page = (Path(temp) / "index.html").read_text(encoding="utf-8")
            files = {p.name for p in Path(temp).iterdir()} | {"bomb2k5.js"}
        self.assertNotRegex(page, r"@\w+@")
        self.assertIn(f'href="{CONFIG["donationUrl"]}"', page)
        self.assertIn(f'data-memory-card-sync="{"true" if CONFIG["relayUrl"] else "false"}"', page)
        used = [u for u in re.findall(r'(?:src|href)="([^"#]+)"', page) if not u.startswith("https://") and u != "./"]
        used += re.findall(r'"([\w-]+\.js(?:on)?)"', self.script)
        self.assertLessEqual(set(used), files)
        self.assertFalse([u for u in used if "/" in u], "the site also works in a subfolder")

    @unittest.skipUnless(RUNTIME, "hell2k is not checked out")
    def test_memory_card_script_takes_our_names(self) -> None:
        script = (build.HELL2K_DIR / "web" / "scripts" / "memory_card.js").read_text(encoding="utf-8")
        ours = (WEB / "saves.js").read_text(encoding="utf-8")
        asked = set(re.findall(r"\bCONFIG\.(\w+)", script))
        self.assertTrue(asked, "the patch for memory_card.js is missing")
        given = ours[ours.index("Hell2kMemoryCardConfig"):]
        self.assertEqual(asked, set(re.findall(r"^  (\w+):", given, re.M)))
        ids = set(re.findall(r'getElementById\("([^"]+)"\)', script)) - {"mc-restore-bak", "mc-confirm-pair", "mc-reject-pair"}
        self.assertLessEqual(ids, set(re.findall(r'\bid="([^"]+)"', self.html)))

    def test_texts_are_never_read_as_markup(self) -> None:
        for name in ("app.js", "saves.js"):
            self.assertNotRegex((WEB / name).read_text(encoding="utf-8"), r"innerHTML|outerHTML|insertAdjacentHTML|document\.write")

    def test_same_edition_as_the_build_script(self) -> None:
        self.assertEqual(CONFIG["discId"], disc.DISC_ID)

    def test_text_of_the_theme_is_readable(self) -> None:
        theme = (WEB / "themes" / f"{CONFIG['theme']}.css").read_text(encoding="utf-8")
        color = {}
        for name, value in re.findall(r"--([\w-]+): (#[0-9a-f]{6})\b", theme):
            color.setdefault(name, value)
        pairs = [(text, ground) for text in ("text", "text-2", "accent") for ground in ("bg", "panel", "panel-alt", "well", "tab")]
        pairs += [("muted", "panel"), ("muted", "well"), ("lcd-ink", "lcd"), ("accent-ink", "accent"), ("err", "panel"), ("ok", "panel")]
        for text, ground in pairs:
            self.assertGreaterEqual(contrast(color[text], color[ground]), 4.5, f"{text} on {ground}")

    def test_every_function_the_page_calls_is_exported(self) -> None:
        source = (ROOT / "src" / "web" / "main.cpp").read_text(encoding="utf-8")
        exported = set(re.findall(r"EMSCRIPTEN_KEEPALIVE [\w *]+?(bomb_\w+)\(", source))
        self.assertEqual(set(re.findall(r"Module\._(bomb_\w+)", self.script)), exported)
        called = set(re.findall(r"Module\.(on\w+)\(", source))
        self.assertLessEqual(called, set(re.findall(r"\b(on\w+)\(", self.script)))


def name_hash(name: str) -> int:
    value = 0
    for char in name.lower().encode("ascii"):
        value = (value * 0x183 + char) & 0xFFFFFFFF
    return value


def make_save(*profiles: tuple[str, dict[str, int]]) -> bytes:
    """A save as docs/SAVEDATA.md describes it, made without the game."""
    body = b""
    for i in range(3):
        name, values = profiles[i] if i < len(profiles) else ("_emptyslot", {})
        table = b"".join(struct.pack("<II", name_hash(key), value) for key, value in values.items())
        body += name.encode().ljust(256, b"\0") + table.ljust(0x800, b"\0")
    return b"CORE" + hashlib.md5(body).digest() + body


NEW = {"_ARCADE_EASY": 1, **{f"HISCORE_STORY{n:02}": 1000 for n in range(1, 11)}}
CASES = {
    "new": make_save(("NEW", NEW)),
    "half": make_save(("ANN", NEW | {f"_STORY{n:02}": 1 for n in range(2, 6)} | {"HISCORE_STORY01": 4321, "_ARCADE_MEDIUM": 1}), ("BOB", NEW)),
    "done": make_save(("ANN", NEW | {f"_STORY{n:02}": 1 for n in range(2, 11)} | {"_ENDSTORY": 1, "_ENDARCADE": 1})),
}


@unittest.skipUnless(shutil.which("node"), "Node is needed to run saves.js")
class SavesTests(unittest.TestCase):
    def run_js(self, code: str) -> object:
        saves = {name: list(data) for name, data in CASES.items()}
        program = (f"const Saves = require({json.dumps(str(WEB / 'saves.js'))});"
                   f"const saves = Object.fromEntries(Object.entries({json.dumps(saves)}).map(([k, v]) => [k, Uint8Array.from(v)]));"
                   "const sum = (name) => Saves.summarizeSave(saves[name], 0);"
                   f"(async () => {{ {code} }})().then((x) => console.log(JSON.stringify(x)));")
        done = subprocess.run(["node", "-"], input=program, capture_output=True, text=True, encoding="utf-8")
        self.assertEqual(done.returncode, 0, done.stderr)
        return json.loads(done.stdout)

    def test_what_a_save_says(self) -> None:
        half, done, new = self.run_js('return [sum("half"), sum("done"), sum("new")].map((s) => s.profiles)')
        # HISCORE_ARCADE..., _CHALLENGE... and _SPECIAL... are missing here, so they count as changed records.
        self.assertEqual([half[0][k] for k in ("name", "story", "challenges", "arcade", "special")], ["ANN", 4, 4, 2, False])
        self.assertEqual(half[0]["records"] - half[1]["records"], 1)
        self.assertEqual((half[1]["name"], half[1]["story"], half[2]), ("BOB", 0, None))
        self.assertEqual((done[0]["story"], done[0]["arcade"], done[0]["special"]), (10, 2, True))
        self.assertEqual((new[0]["story"], new[1]), (0, None))

    def test_damaged_and_foreign_files_are_refused(self) -> None:
        errors = self.run_js('''const bad = saves.half.slice(); bad[500] ^= 1;
            return [bad, saves.half.slice(0, 100), new Uint8Array(6932)].map((b) => { try { Saves.summarizeSave(b, 0); return ""; } catch (e) { return e.message; } });''')
        self.assertEqual(errors, ["this save is damaged"] + ["this is not a Smart Bomb save"] * 2)

    def test_what_replacing_a_save_loses(self) -> None:
        gain, loss, other, first = self.run_js('''return [["half", "half"], ["done", "half"], ["new", "half"], [null, "new"]]
            .map(([a, b]) => Saves.computeDelta(a && sum(a), sum(b)))''')
        self.assertEqual((gain["regressions"], gain["isPureUpgrade"]), ([], False))
        self.assertEqual(loss["regressions"], ["6 story of ANN", "6 challenges of ANN"])
        self.assertEqual(other["regressions"], ["profile NEW (it becomes ANN)"])
        self.assertTrue(first["isPureUpgrade"])

    def test_backup_round_trip(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "saves.zip"
            size = self.run_js(f'''const blob = Saves.makeZip([{{ name: "ULUS10016/BOMBSAVE.BIN", data: saves.half }}, {{ name: "ULUS10016/PARAM.SFO", data: Uint8Array.of(1, 2) }}]);
                require("fs").writeFileSync({json.dumps(str(path))}, Buffer.from(await blob.arrayBuffer()));
                return (await Saves.filesOfSave(await blob.arrayBuffer())).get("BOMBSAVE.BIN").length;''')
            self.assertEqual(size, 6932)
            import zipfile
            with zipfile.ZipFile(path) as made:
                self.assertIsNone(made.testzip())
                self.assertEqual(made.read("ULUS10016/BOMBSAVE.BIN"), CASES["half"])
            with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as packed:
                packed.writestr("ms0/PSP/SAVEDATA/ULUS10016/BOMBSAVE.BIN", CASES["done"])
                packed.writestr("ms0/PSP/SAVEDATA/ULUS10016/../../evil.txt", b"x")
            names = self.run_js(f'''const b = require("fs").readFileSync({json.dumps(str(path))});
                return [...(await Saves.filesOfSave(b.buffer.slice(b.byteOffset, b.byteOffset + b.length))).keys()];''')
            self.assertEqual(names, ["BOMBSAVE.BIN"])


if __name__ == "__main__":
    unittest.main()
