"""Fail when copyrighted game data or generated game code is about to be published.

Without arguments: every tracked or non-ignored file in the repository.
With arguments: built folders or archives (.zip, .apk, .aab). Those are gitignored, so the
repository scan never sees them; check them separately before every upload.

Rules live in config/publish_check.json. Stdlib only.
"""

from __future__ import annotations

import io
import json
import re
import subprocess
import sys
import zipfile
from pathlib import Path, PurePosixPath
from typing import Iterator

ROOT = Path(__file__).resolve().parent.parent
ARCHIVES = {".zip", ".apk", ".aab"}
CODE = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".inc"}


class Rules:
    def __init__(self, data: dict) -> None:
        self.game_extensions = {e.lower() for e in data["game_extensions"]}
        self.build_extensions = {e.lower() for e in data["build_extensions"]}
        self.filenames = {n.lower() for n in data["game_filenames"]}
        self.patterns = [re.compile(p, re.IGNORECASE) for p in data["game_name_patterns"]]
        self.magics = [(bytes.fromhex(m["hex"]), m["what"]) for m in data["game_magics"]]
        self.markers = [re.compile(p) for p in data["generated_code_markers"]]

    @property
    def customized(self) -> bool:
        return bool(self.filenames or self.patterns or self.magics)


def load_rules(root: Path = ROOT) -> Rules:
    return Rules(json.loads((root / "config" / "publish_check.json").read_text(encoding="utf-8")))


def check_blob(name: str, data: bytes, rules: Rules, *, built: bool) -> list[str]:
    """Problems with one file. Built artifacts may contain .exe/.wasm/.so; the repository may not."""
    path = PurePosixPath(name.replace("\\", "/"))
    suffix = path.suffix.lower()
    found: list[str] = []
    if suffix in rules.game_extensions or (not built and suffix in rules.build_extensions):
        found.append(f"{name}: forbidden extension '{suffix}'")
    if path.name.lower() in rules.filenames or any(p.search(path.name) for p in rules.patterns):
        found.append(f"{name}: game file name")
    found += [f"{name}: {what} header" for magic, what in rules.magics if data.startswith(magic)]
    if suffix in CODE:
        text = data.decode("utf-8", errors="ignore")
        if any(p.search(text) for p in rules.markers):
            found.append(f"{name}: looks like generated game code")
    if suffix in ARCHIVES:
        try:
            with zipfile.ZipFile(io.BytesIO(data)) as archive:
                for info in archive.infolist():
                    if not info.is_dir():
                        found += check_blob(f"{name}!{info.filename}", archive.read(info), rules, built=built)
        except zipfile.BadZipFile:
            found.append(f"{name}: unreadable archive")
    return found


def repo_files(root: Path) -> list[Path]:
    out = subprocess.run(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"],
        cwd=root, capture_output=True, check=True,
    ).stdout.decode("utf-8", errors="surrogateescape")
    return [root / name for name in out.split("\0") if name and (root / name).is_file()]


def built_files(paths: list[str]) -> Iterator[Path]:
    for path in map(Path, paths):
        if path.is_file():
            yield path
        elif path.is_dir():
            yield from (p for p in sorted(path.rglob("*")) if p.is_file())
        else:
            raise FileNotFoundError(path)


def main(paths: list[str]) -> int:
    rules = load_rules()
    try:
        files = list(built_files(paths)) if paths else repo_files(ROOT)
    except FileNotFoundError as exc:
        print(f"publish_check FAILED: {exc} does not exist", file=sys.stderr)
        return 1
    if not files:
        print("publish_check FAILED: nothing to check", file=sys.stderr)
        return 1
    problems: list[str] = []
    for path in files:
        problems += check_blob(path.as_posix(), path.read_bytes(), rules, built=bool(paths))
    if problems:
        print(f"publish_check FAILED ({len(problems)}):", file=sys.stderr)
        for problem in problems:
            print(f"  - {problem}", file=sys.stderr)
        return 1
    print(f"publish_check PASSED ({len(files)} files).")
    if not rules.customized:
        print("publish_check WARNING: no rules for this game yet; fill config/publish_check.json.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
