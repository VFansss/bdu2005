"""The app's save code (SaveSummary.java, Backup.java) on a plain JDK, compared with the page's saves.js.
Needs a JDK 21, the Android SDK (only its list of classes) and Node."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT), str(ROOT / "tests")]

import build  # noqa: E402
from test_web_page import CASES, CONFIG, WEB  # noqa: E402

MAIN = ROOT / "android" / "app" / "src" / "main"
SHARED = build.HELL2K_DIR / "android" / "app" / "src" / "main" / "java" / "org" / "hell2k" / "app"
EXE = ".exe" if os.name == "nt" else ""
ANDROID = "{http://schemas.android.com/apk/res/android}"
# Another package than SaveSummary's, whose numbers are not public: it reads them by reflection.
HARNESS = """package org.bomb2k5.app;
import java.io.*; import java.lang.reflect.*; import java.nio.file.*; import java.util.*;
import org.hell2k.app.SaveSummary;
public class Harness {
    static Object field(Object of, String name) throws Exception { Field f = of.getClass().getDeclaredField(name); f.setAccessible(true); return f.get(of); }
    static SaveSummary read(String file) throws Exception { return SaveSummary.parse(Files.readAllBytes(Paths.get(file)), 0); }
    public static void main(String[] a) throws Exception {
        if (a[0].equals("read")) {
            SaveSummary s = read(a[1]);
            if (s == null) { System.out.println("refused"); return; }
            for (Object p : (Object[]) field(s, "profiles"))
                System.out.println(p == null ? "free" : field(p, "name") + " " + Arrays.toString((int[]) field(p, "parts")) + " " + field(p, "special"));
        } else if (a[0].equals("delta")) {
            SaveSummary.SaveDelta d = SaveSummary.computeDelta(a[1].isEmpty() ? null : read(a[1]), read(a[2]));
            System.out.println(d.regressions + " " + d.isPureUpgrade + " " + d.identical);
        } else if (a[0].equals("restore")) {
            try { Backup.restore(new File(a[2]), Backup.read(new FileInputStream(a[1]))); System.out.println("restored"); }
            catch (IOException e) { System.out.println(e.getMessage()); }
        } else Backup.write(new File(a[1]), new FileOutputStream(a[2]));
    }
}
"""


class AndroidSavesTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        try:
            java, sdk = build.find_java() / "bin", build.find_android_sdk()
        except build.ToolError as error:
            raise unittest.SkipTest(str(error)) from None
        if not shutil.which("node"):
            raise unittest.SkipTest("Node is needed to run saves.js")
        cls.folder = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.folder.cleanup)
        cls.temp = Path(cls.folder.name)
        classes = cls.temp / "classes"
        harness = cls.temp / "Harness.java"
        harness.write_text(HARNESS, encoding="utf-8")
        android = sorted((sdk / "platforms").glob("*/android.jar"))[-1]
        ours = [MAIN / "java/org/hell2k/app" / f"{n}.java" for n in ("SaveSummary", "MemoryCardConfig")]
        ours += [MAIN / "java/org/bomb2k5/app" / f"{n}.java" for n in ("Backup", "Portal")]
        done = subprocess.run([str(java / f"javac{EXE}"), "-nowarn", "-proc:none", "-encoding", "UTF-8", "-cp", str(android),
                               "-d", str(classes), str(harness), *map(str, ours)], capture_output=True, text=True)
        if done.returncode:
            raise AssertionError(done.stderr)
        cls.java = [str(java / f"java{EXE}"), "-cp", str(classes), "org.bomb2k5.app.Harness"]
        cls.files = {"": ""}
        for name, data in CASES.items():
            cls.files[name] = str(cls.temp / f"{name}.bin")
            Path(cls.files[name]).write_bytes(data)

    def run_java(self, *arguments: object) -> str:
        done = subprocess.run([*self.java, *map(str, arguments)], capture_output=True, text=True, encoding="utf-8")
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.strip()

    def run_js(self, code: str) -> object:
        program = f"const S = require({json.dumps(str(WEB / 'saves.js'))}), read = (f) => S.summarizeSave(new Uint8Array(require('fs').readFileSync(f)), 0);"
        done = subprocess.run(["node", "-"], input=f"{program} console.log(JSON.stringify({code}));", capture_output=True, text=True, encoding="utf-8")
        self.assertEqual(done.returncode, 0, done.stderr)
        return json.loads(done.stdout)

    def test_app_and_page_read_the_same(self) -> None:
        for name in CASES:
            page = self.run_js(f"read({json.dumps(self.files[name])}).profiles")
            told = [f"{p['name']} {[p[k] for k in ('story', 'challenges', 'arcade', 'records')]} {str(p['special']).lower()}" if p else "free"
                    for p in page]
            self.assertEqual(self.run_java("read", self.files[name]).splitlines(), told)
        damaged = bytearray(CASES["half"])
        damaged[500] ^= 1
        path = self.temp / "damaged.bin"
        path.write_bytes(damaged)
        self.assertEqual(self.run_java("read", path), "refused")

    def test_app_and_page_see_the_same_losses(self) -> None:
        for before, after in (("half", "half"), ("done", "half"), ("new", "half"), ("", "new")):
            first = f"read({json.dumps(self.files[before])})" if before else "null"
            page = self.run_js(f"S.computeDelta({first}, read({json.dumps(self.files[after])}))")
            told = f"[{', '.join(page['regressions'])}] {str(page['isPureUpgrade']).lower()} {str(before == after).lower()}"
            self.assertEqual(self.run_java("delta", self.files[before], self.files[after]), told)

    def test_backups(self) -> None:
        import zipfile
        stick, copy = self.temp / "stick", self.temp / "copy.zip"
        folder = stick / "PSP" / "SAVEDATA" / "ULUS10016"
        folder.mkdir(parents=True)
        (folder / "BOMBSAVE.BIN").write_bytes(CASES["half"])
        (folder / "BOMBSAVE.BIN.bak").write_bytes(b"old")
        self.run_java("write", stick, copy)
        with zipfile.ZipFile(copy) as made:
            self.assertEqual(made.namelist(), ["ULUS10016/BOMBSAVE.BIN"])
        with zipfile.ZipFile(copy, "w", zipfile.ZIP_DEFLATED) as packed:
            packed.writestr("ms0/PSP/SAVEDATA/ULUS10016/BOMBSAVE.BIN", CASES["done"])
            packed.writestr("ms0/PSP/SAVEDATA/ULUS10016/../../evil.txt", b"x")
        self.assertEqual(self.run_java("restore", copy, stick), "restored")
        self.assertEqual({f.name: f.read_bytes() for f in folder.iterdir()},
                         {"BOMBSAVE.BIN": CASES["done"], "BOMBSAVE.BIN.bak": CASES["half"]})
        with zipfile.ZipFile(copy, "w") as packed:
            packed.writestr("ULUS10172DATA00/BH2000.BIN", b"x")
        self.assertEqual(self.run_java("restore", copy, stick), "no Smart Bomb save in that file")


class AndroidMemoryCardTests(unittest.TestCase):
    def test_app_and_page_have_the_same_names(self) -> None:
        config = (MAIN / "java/org/hell2k/app/MemoryCardConfig.java").read_text(encoding="utf-8")
        page = (WEB / "saves.js").read_text(encoding="utf-8")
        name = page.split('Hell2kMemoryCardConfig = {\n  name: "')[1].split('"')[0]
        self.assertIn(f'NAME = "{name}"', config)
        self.assertEqual(name, CONFIG["projectName"])
        for value in ("ULUS10016", "BOMBSAVE.BIN"):
            self.assertIn(f'"{value}"', config)
            self.assertIn(f'"{value}"', page)

    @unittest.skipUnless((SHARED / "MemoryCardConfig.java").is_file(), "hell2k is not prepared")
    def test_shared_files_know_nothing_of_the_other_game(self) -> None:
        for name in ("MemoryCardEngine", "MemoryCardView", "MemoryCardActivity", "SaveDocumentsProvider", "WssClient"):
            self.assertNotRegex((SHARED / f"{name}.java").read_text(encoding="utf-8"), r"BH2000|ULUS|sss-net|GameFiles|\"hell2k")

    def test_only_the_system_picker_opens_the_saves(self) -> None:
        provider = ET.parse(MAIN / "AndroidManifest.xml").getroot().find("application/provider")
        self.assertEqual(provider.get(ANDROID + "permission"), "android.permission.MANAGE_DOCUMENTS")
        self.assertEqual(provider.get(ANDROID + "authorities"), "${applicationId}.saves")


if __name__ == "__main__":
    unittest.main()
