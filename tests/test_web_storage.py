"""What the page stores in the browser. All sites of one owner on github.io share localStorage, databases, files and
caches: every name must begin with this project's, and nothing may delete what is not ours."""

import json
import re
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

import build  # noqa: E402

WEB = ROOT / "web"
RUNTIME = (build.HELL2K_DIR / "web" / "scripts" / "memory_card.js").is_file()
OURS = re.compile(r"/bomb2k5/\w|bomb2k5[-_.]\w")

# Calls that take a name, and the name they are given.
NAMED = re.compile(r"(?:\.(?:getItem|setItem|removeItem|getFileHandle|getDirectoryHandle|removeEntry|deleteDatabase)|"
                   r"indexedDB\??\.open|caches\??\.(?:open|delete|has)|FS\.mount\(IDBFS, *\{[^}]*\}, *)\(?\s*([^,()]+)")
# Ways to reach data without a name, so also that of other sites.
GLOBAL = re.compile(r"(?:local|session)Storage\??\.(?!(?:get|set|remove)Item\b)\w+|(?:local|session)Storage\s*(?:\?\.)?\[|"
                    r"\([^()]*Storage\)|= *(?:window\.)?(?:local|session)Storage\b(?!\s*\??[.\[])|indexedDB\??\.databases|caches\??\.(?:keys|match)\b|"
                    r"\bgetRegistrations\b|Clear-Site-Data|\.(?:entries|keys|values)\(\)[^;\n]*removeEntry|\.remove\(\{ *recursive", re.IGNORECASE)


def values_of(name: str, source: str) -> list[str]:
    """The texts a name in the code can stand for: a text, a constant, or the variable of a loop over constants."""
    name = name.strip()
    if text := re.fullmatch(r"""["'`]([^"'`$]+)["'`]""", name):
        return [text[1]]
    if not re.fullmatch(r"\w+", name):
        return []
    if loop := re.search(rf"for \((?:const|let|var) {name} of \[([^\]]+)\]", source):
        return [value for item in loop[1].split(",") for value in values_of(item, source) or [""]]
    if constant := re.search(rf"\b(?:const|let|var) {name} = (NAME \+ )?[\"'`]([^\"'`$]+)[\"'`];", source):
        return [("bomb2k5" if constant[1] else "") + constant[2]]  # NAME is hell2k's, tested below
    return []


def problems(source: str) -> list[str]:
    found = [f"reaches everything: {match[0]}" for match in GLOBAL.finditer(source)]
    for match in NAMED.finditer(source):
        values = values_of(match[1], source)
        if not values or not all(OURS.match(value) for value in values):
            found.append(f"not a name of ours: {match[0]} -> {values}")
    return found


class StoredNamesTests(unittest.TestCase):
    def test_our_files(self) -> None:
        for path in sorted([*WEB.glob("*.js"), *WEB.glob("*.html"), *(ROOT / "src" / "web").glob("*.cpp")]):
            self.assertEqual(problems(path.read_text(encoding="utf-8")), [], path.name)

    @unittest.skipUnless(RUNTIME, "hell2k is not checked out")
    def test_files_of_hell2k_in_the_site(self) -> None:
        """Among them the service worker, which must not keep or delete caches."""
        for name, source in build.WEB_FROM_HELL2K.items():
            if name.endswith(".js"):
                self.assertEqual(problems((build.HELL2K_DIR / "web" / source).read_text(encoding="utf-8")), [], name)
        script = (build.HELL2K_DIR / "web" / "scripts" / "memory_card.js").read_text(encoding="utf-8")
        self.assertIn('var NAME = CONFIG.name || "hell2k";', script)
        self.assertIn('  name: "bomb2k5",', (WEB / "saves.js").read_text(encoding="utf-8"))

    def test_the_check_sees_the_names_we_know(self) -> None:
        """If the code is written differently one day, the check must not pass because it finds nothing."""
        source = (WEB / "app.js").read_text(encoding="utf-8")
        seen = {value for match in NAMED.finditer(source) for value in values_of(match[1], source)}
        self.assertLessEqual({"bomb2k5-settings", "bomb2k5-disc.iso", "/bomb2k5/ms0", "/bomb2k5/ms0_debug"}, seen)

    def test_wrong_code_is_refused(self) -> None:
        for code in ('localStorage.clear()', 'sessionStorage.clear()', 'localStorage.setItem("settings", 1)', 'localStorage["x"] = 1',
                     'localStorage.volume = 1', 'const K = "hell2k-x"; localStorage.getItem(K)', 'localStorage.getItem(unknown)',
                     'localStorage.setItem(`${x}-y`, 1)', 'Object.keys(localStorage)', 'const all = localStorage;',
                     'indexedDB.databases()', 'indexedDB.deleteDatabase("/game")', 'indexedDB.open("saves")', 'caches.keys()',
                     'caches.open("v1")', 'caches.delete(key)', 'folder.getFileHandle("disc.iso")', 'folder.removeEntry(name)',
                     'root.remove({ recursive: true })', 'FS.mount(IDBFS, {}, "/ms0")', 'FS.mount(IDBFS, { autoPersist: true }, "/game/ms0")',
                     'for (const f of ["/bomb2k5/ms0", "/ms0"]) FS.mount(IDBFS, {}, f)', 'localStorage.getItem("bomb2k50")'):
            self.assertTrue(problems(code), code)
        for code in ('localStorage.setItem("bomb2k5-x", 1)', 'caches.open("bomb2k5-v1")', 'FS.mount(IDBFS, {}, "/bomb2k5/ms0")',
                     'const K = "bomb2k5-x"; sessionStorage.removeItem(K)', 'indexedDB.open("bomb2k5-x")'):
            self.assertEqual(problems(code), [], code)

    def test_page_program_and_sync_use_the_same_folder(self) -> None:
        page = (WEB / "app.js").read_text(encoding="utf-8")
        program = (ROOT / "src" / "web" / "main.cpp").read_text(encoding="utf-8")
        folders = set(re.findall(r'"([^"]*\bms0\w*)"', page))
        self.assertEqual(folders, {"/bomb2k5/ms0", "/bomb2k5/ms0_debug"})
        self.assertEqual(set(re.findall(r'"([^"]*\bms0\w*)"', program)), folders)
        self.assertIn("saveDir: `/bomb2k5/ms0/PSP/SAVEDATA/", (WEB / "saves.js").read_text(encoding="utf-8"))

    def test_the_iso_is_kept_only_when_asked(self) -> None:
        html = (WEB / "index.html").read_text(encoding="utf-8")
        box = re.search(r'<input id="remember"[^>]*>', html)[0]
        self.assertNotIn("checked", box)
        self.assertIn('autocomplete="off"', box, "Firefox would bring back the tick of the last visit")
        self.assertRegex(html, r'<span id="iso-size">\d+ MB</span>')
        self.assertIn('if (!fromCopy && $("remember").checked)', (WEB / "app.js").read_text(encoding="utf-8"))

    def test_when_the_page_asks(self) -> None:
        """On Play, after an import and after a save received: never by itself."""
        page = (WEB / "app.js").read_text(encoding="utf-8")
        self.assertEqual(page.count("PageStorage.protect()"), 2)
        play = page[page.index('$("btn-start").addEventListener'):]
        self.assertIn("PageStorage.protect()", play[:play.index("await ")])
        imported = page[page.index('$("import-file").addEventListener'):]
        self.assertIn("PageStorage.protect()", imported[imported.index("storeSaves()"):imported.index("catch (e)")])
        self.assertIn("onSaveReceived: () => window.PageStorage.protect()", (WEB / "saves.js").read_text(encoding="utf-8"))


@unittest.skipUnless(shutil.which("node"), "Node is needed to run storage.js")
class PersistTests(unittest.TestCase):
    def run_js(self, manager: str, code: str, visit: str = "memory") -> dict:
        program = f"""
            const {{ makePageStorage, STORAGE_ASKED }} = require({json.dumps(str(WEB / "storage.js"))});
            console.warn = () => {{}};
            let asked = 0, text = "";
            const kept = new Map();
            const memory = () => ({{ getItem: (k) => kept.get(k) ?? null, setItem: (k, v) => kept.set(k, v) }});
            const blocked = () => {{ throw new Error("storage is off"); }};
            const manager = {manager};
            const page = () => makePageStorage(manager, {visit}, (t) => {{ text = t; }});
            const storage = page();
            (async () => {{ {code}; console.log(JSON.stringify({{ state: storage.state(), asked, text, names: [...kept.keys()] }})); }})();"""
        result = subprocess.run(["node", "-e", program], capture_output=True, encoding="utf-8", check=False)
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads(result.stdout)

    @staticmethod
    def browser(answer: str, before: str = "false") -> str:
        return (f"{{ kept: {before}, async persisted() {{ return this.kept; }}, async ask() {{ asked++; {answer} }}, "
                "async persist() { return this.kept = await this.ask(); } }")

    def test_granted(self) -> None:
        result = self.run_js(self.browser("return true;"), "await storage.protect(); await storage.protect()")
        self.assertEqual((result["state"], result["asked"]), ("protected", 1))
        self.assertIn("Clearing this site's data deletes them anyway", result["text"])
        self.assertTrue(all(OURS.match(name) for name in result["names"]))

    def test_already_granted(self) -> None:
        result = self.run_js(self.browser("return true;", before="true"), "await storage.protect()")
        self.assertEqual((result["state"], result["asked"]), ("protected", 0))

    def test_refused_and_asked_once_per_visit(self) -> None:
        for visit in ("memory", "blocked"):
            result = self.run_js(self.browser("return false;"), "await Promise.all([storage.protect(), storage.protect()]); await storage.protect()", visit)
            self.assertEqual((result["state"], result["asked"]), ("not protected", 1), visit)
            self.assertIn("export a ZIP backup", result["text"])
        result = self.run_js(self.browser("return false;"), "await storage.protect(); await page().protect()")
        self.assertEqual(result["asked"], 1, "a reload is the same visit")

    def test_unsupported(self) -> None:
        for manager in ("undefined", "{}", "{ persisted: async () => false }", "{ persisted: () => { throw new Error() }, persist: 1 }"):
            result = self.run_js(manager, "await storage.refresh(); await storage.protect()")
            self.assertEqual((result["state"], result["asked"]), ("unsupported", 0), manager)
            self.assertIn("export a ZIP backup", result["text"])

    def test_failure_is_not_an_error_of_the_page(self) -> None:
        result = self.run_js(self.browser('throw new TypeError("no");'), "await storage.protect()")
        self.assertEqual((result["state"], result["asked"]), ("not protected", 1))

    def test_an_answer_that_never_comes_leaves_the_state(self) -> None:
        """Firefox waits for the player: the page does not wait for this answer, and says what is true meanwhile."""
        result = self.run_js(self.browser("return new Promise(() => {});"), "storage.protect(); await new Promise((done) => setTimeout(done, 20))")
        self.assertEqual((result["state"], result["asked"]), ("not protected", 1))

    def test_looking_never_asks(self) -> None:
        self.assertEqual(self.run_js(self.browser("return true;"), "await storage.refresh()")["asked"], 0)


if __name__ == "__main__":
    unittest.main()
