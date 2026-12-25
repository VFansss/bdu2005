"""Tests for config/controls.json, the buttons shown on touch screens."""

import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUTTONS = {"dpad", "stick", "l", "r", "cross", "circle", "square", "triangle", "start", "select"}
UNUSED = {"Mole", "Jigsaw", "Difference"}  # in the program, but in no mode of the game


class ControlsTests(unittest.TestCase):
    def setUp(self) -> None:
        self.controls = json.loads((ROOT / "config" / "controls.json").read_text(encoding="utf-8"))

    def test_only_known_buttons(self) -> None:
        for name, shown in {"always": self.controls["always"], "menus": self.controls["menus"], **self.controls["minigames"]}.items():
            with self.subTest(name=name):
                self.assertLessEqual(set(shown), BUTTONS)

    def test_menus_can_be_used(self) -> None:
        self.assertLessEqual({"start", "cross", "triangle", "dpad"}, set(self.controls["always"]))

    def test_every_minigame_of_the_program_is_there(self) -> None:
        source = (ROOT / "src" / "game" / "minigames.hpp").read_text(encoding="utf-8")
        names = set(re.findall(r'"(\w+)"', source.split("kMinigames{")[1].split("};")[0]))
        self.assertEqual(set(self.controls["minigames"]), (names - UNUSED) | {"Bomb", "RobotMoving"})

    def test_the_buttons_hide_only_where_the_picture_can_be_touched(self) -> None:
        puzzles = "".join((ROOT / "src" / "game" / name).read_text(encoding="utf-8") for name in ("direct_touch.cpp", "board_touch.cpp"))
        places = (ROOT / "src" / "game" / "menu_touch.cpp").read_text(encoding="utf-8")
        names = set(re.findall(r'minigame_name\(\w+\) == "(\w+)"', puzzles)) | set(re.findall(r'case Place::\w+: return "(\w+)"', places))
        self.assertEqual(set(self.controls["touch"]), (names - {"Scene"}) | {"RobotMoving"} | set(self.controls["kept"]))

    def test_audio_pulse_keeps_its_four_buttons(self) -> None:
        self.assertEqual(set(self.controls["kept"]["Pulse"]), {"triangle", "circle", "cross", "square"})
        shown = self.controls["always"] + self.controls["minigames"]["Pulse"]
        self.assertLessEqual(set(self.controls["kept"]["Pulse"]), set(shown))

    def test_the_robot_can_be_called_back(self) -> None:
        self.assertEqual(self.controls["cancel"], ["RobotMoving"])
        self.assertIn('"RobotMoving"', (ROOT / "src" / "game" / "direct_touch.cpp").read_text(encoding="utf-8"))
        self.assertIn('data-name="cancel" data-button="1000"', (ROOT / "web" / "index.html").read_text(encoding="utf-8"))
        self.assertIn('case "cancel":', (ROOT / "android/app/src/main/java/org/bomb2k5/app/TouchOverlayView.java").read_text(encoding="utf-8"))

    def test_a_scene_only_has_the_button_that_skips_it(self) -> None:
        self.assertEqual(self.controls["scenes"], ["start"])
        java = (ROOT / "android/app/src/main/java/org/bomb2k5/app/GameActivity.java").read_text(encoding="utf-8")
        for source in (java, (ROOT / "web/app.js").read_text(encoding="utf-8"), (ROOT / "src/game/menu_touch.cpp").read_text(encoding="utf-8")):
            self.assertIn('"Scene"', source)

    def test_nothing_is_shown_while_the_introduction_is_skipped(self) -> None:
        for name in ("android/app/src/main/java/org/bomb2k5/app/GameActivity.java", "web/app.js", "src/game/session.hpp", "src/app/android.cpp"):
            with self.subTest(name=name):
                self.assertIn('"Skipping"', (ROOT / name).read_text(encoding="utf-8"))

    def test_android_and_the_page_know_the_same_buttons(self) -> None:
        java = (ROOT / "android/app/src/main/java/org/bomb2k5/app/TouchOverlayView.java").read_text(encoding="utf-8")
        page = (ROOT / "web/index.html").read_text(encoding="utf-8")
        for name in BUTTONS:
            with self.subTest(name=name):
                self.assertIn(f'case "{name}":', java)
                self.assertRegex(page, rf'data-name="{name}"')


if __name__ == "__main__":
    unittest.main()
