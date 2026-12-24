"""Tests for tools/publish_check.py. They need no game data."""

import io
import sys
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import publish_check  # noqa: E402

RULES = publish_check.Rules({
    "game_extensions": [".iso"],
    "build_extensions": [".wasm"],
    "game_filenames": ["BOOT.BIN"],
    "game_name_patterns": [r"^b\d{2}_ol\.bin$"],
    "game_magics": [{"hex": "50534d46", "what": "PSMF movie"}],
    "generated_code_markers": [r"\bvoid\s+sub_[0-9A-Fa-f]{6,}\s*\("],
})


def check(name: str, data: bytes = b"x", built: bool = False) -> list[str]:
    return publish_check.check_blob(name, data, RULES, built=built)


class PublishCheckTests(unittest.TestCase):
    def test_clean_source_passes(self) -> None:
        self.assertEqual(check("src/main.cpp", b"int main() {}"), [])

    def test_game_files_are_blocked_everywhere(self) -> None:
        for built in (False, True):
            for name in ("a/Game.ISO", "boot.bin", "b07_ol.bin"):
                self.assertTrue(check(name, built=built), name)

    def test_renamed_game_data_is_caught_by_magic(self) -> None:
        self.assertTrue(check("notes.dat", b"PSMF0014"))

    def test_generated_code_is_blocked_even_late_in_the_file(self) -> None:
        self.assertTrue(check("unit.cpp", b"\n" * 9000 + b"void sub_089A3270(Ctx& c) {}"))

    def test_build_outputs_are_allowed_only_in_artifacts(self) -> None:
        self.assertTrue(check("index.wasm"))
        self.assertEqual(check("index.wasm", built=True), [])

    def test_archives_are_opened(self) -> None:
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as z:
            z.writestr("assets/BOOT.BIN", b"x")
        self.assertTrue(check("app.apk", buffer.getvalue(), built=True))

    def test_missing_artifact_fails(self) -> None:
        self.assertEqual(publish_check.main([str(ROOT / "does-not-exist")]), 1)


if __name__ == "__main__":
    unittest.main()
