"""Memory Card Sync joins devices only if every version asks the same service: one address, written in one place."""

import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RELAY = json.loads((ROOT / "config" / "web-portal.json").read_text(encoding="utf-8"))["relayUrl"]


class RelayTests(unittest.TestCase):
    def test_the_address_is_of_this_game(self) -> None:
        self.assertRegex(RELAY, r"^https://[a-z0-9.-]+/v1/games/bomb2k5$")

    def test_nobody_else_writes_the_address(self) -> None:
        host = re.sub(r"^https://|/.*$", "", RELAY)
        sources = [ROOT / "CMakeLists.txt", ROOT / "build.py"]
        for folder in ("src/app", "src/game", "web", "android/app/src", "cmake", "tools"):
            sources += [f for f in (ROOT / folder).rglob("*") if f.suffix in (".cpp", ".hpp", ".java", ".js", ".html", ".xml", ".cmake", ".py")]
        for file in sources:
            text = file.read_text(encoding="utf-8")
            self.assertNotIn(host, text, file)
            self.assertNotIn("/v1/games/", text, file)

    def test_every_version_reads_it(self) -> None:
        for file, wanted in (("CMakeLists.txt", "relayUrl"), ("build.py", "relayUrl"),
                             ("android/app/src/main/java/org/hell2k/app/MemoryCardConfig.java", '"relayUrl"')):
            self.assertIn(wanted, (ROOT / file).read_text(encoding="utf-8"), file)


if __name__ == "__main__":
    unittest.main()
