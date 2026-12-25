#!/usr/bin/env python3
"""bomb2k5: one program to build, run, install, verify (Python 3 stdlib only, no WSL2, no Bash).

  build.py                       menu with every command
  build.py <category> <command>  run one command, for example: build.py check legal

To add a command, write its function and add one line to COMMANDS. Menu, help and tests follow.
"""

from __future__ import annotations

import argparse
import datetime
import functools
import hashlib
import html
import http.server
import json
import mimetypes
import os
import platform
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import zipfile
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Sequence

ROOT = Path(__file__).resolve().parent
BUILD_DIR = ROOT / "build"  # unfinished pieces: deleting it only means compiling again
DIST_DIR = ROOT / "dist"  # finished, can be published: one folder per build command
PRIVATE_DIR = ROOT / "private"  # finished, with game data or code made from it: never published
WORK_DIR = ROOT / "work"  # extracted from the game: never published, safe to delete
HELL2K_DIR = ROOT / "src" / "third_party" / "hell2k"  # submodule: Git pins the commit
RUNTIME_STAMP = ".bomb2k5-patches"
NAME = "bomb2k5"
SERVE_PORT = 8080
DEV_PORT = 5173
SYSTEM = {"Windows": "windows", "Darwin": "macos", "Linux": "linux"}.get(platform.system(), "unknown")
MACHINE = platform.machine().lower()
MACHINE = {"amd64": "x64", "x86_64": "x64", "aarch64": "arm64"}.get(MACHINE, MACHINE)
SYSTEMS = {"windows": "Windows", "linux": "Linux", "macos": "macOS"}

sys.path.insert(0, str(ROOT / "tools"))
import disc  # noqa: E402
import icons  # noqa: E402
import publish_check  # noqa: E402

VERSION_RE = re.compile(r"\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?")


class ToolError(RuntimeError):
    """A tool or artifact is missing or failed; the message says how to fix it."""


# ---- tools & processes ---------------------------------------------------------------------

TOOL_HINT = "run 'build.py install tools', or install it yourself"


def tool(name: str) -> str:
    found = shutil.which(name)
    if not found:
        raise ToolError(f"'{name}' not found: {TOOL_HINT}")
    return found


def tool_version(name: str) -> str:
    path = shutil.which(name)
    if not path:
        return "missing"
    try:
        out = subprocess.run([path, "--version"], capture_output=True, text=True, timeout=15)
    except (OSError, subprocess.TimeoutExpired):
        return "?"
    lines = (out.stdout or out.stderr).strip().splitlines()
    return lines[0] if lines else "?"


def run(cmd: Sequence[str], *, cwd: Path = ROOT, env: dict[str, str] | None = None) -> None:
    print(f"[build.py] {' '.join(cmd)}", flush=True)
    code = subprocess.run(list(cmd), cwd=cwd, env=env).returncode
    if code != 0:
        raise ToolError(f"failed (exit {code}): {' '.join(cmd)}")


def script(line: str) -> Callable[[argparse.Namespace], int]:
    """A command that runs one program, for example script("npm run build")."""
    def func(_args: argparse.Namespace) -> int:
        program, *rest = line.split()
        run([tool(program), *rest])
        return 0
    return func


# ---- version & release notes ---------------------------------------------------------------

def project_version() -> str:
    version = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
    if not VERSION_RE.fullmatch(version):
        raise ToolError(f"invalid VERSION '{version}' (expected MAJOR.MINOR.PATCH[-prerelease])")
    return version


def cmd_check_version(args: argparse.Namespace) -> int:
    expected = f"v{project_version()}"
    if args.tag != expected:
        raise ToolError(f"tag '{args.tag}' does not match VERSION ('{expected}')")
    print(f"[build.py] {args.tag} matches VERSION.")
    return 0


def bumped(version: str, part: str) -> str:
    if "-" in version:
        raise ToolError(f"VERSION is the pre-release '{version}': edit the file by hand")
    major, minor, patch = map(int, version.split("."))
    return f"{major}.{minor + 1}.0" if part == "minor" else f"{major}.{minor}.{patch + 1}"


def cmd_bump(part: str) -> int:
    """Minor or patch. Major is the owner's decision, made by hand."""
    old = project_version()
    new = bumped(old, part)
    (ROOT / "VERSION").write_text(new + "\n", encoding="utf-8", newline="\n")
    print(f"[build.py] VERSION: {old} -> {new}")
    return 0


NOTE_GROUPS = (("Features", "feat"), ("Fixes", "fix"), ("Performance", "perf"))
COMMIT_RE = re.compile(r"^(?P<type>[a-z]+)(?:\((?P<scope>[^)]+)\))?!?:\s*(?P<desc>.+)$")
PR_COMMIT_RE = re.compile(r"^Merge pull request #\d+|\(#\d+\)\s*$")  # merge commit or squash


def git_lines(*args: str) -> list[str]:
    out = subprocess.run([tool("git"), *args], cwd=ROOT, capture_output=True, text=True, encoding="utf-8")
    if out.returncode != 0:
        raise ToolError(f"git {' '.join(args)}: {out.stderr.strip()}")
    return [line for line in out.stdout.splitlines() if line.strip()]


def previous_tag(tag: str, tags: Sequence[str]) -> str | None:
    """First older tag in `tags` (newest first). Stable releases skip prerelease tags."""
    for candidate in tags:
        if candidate != tag and ("-" in tag or "-" not in candidate):
            return candidate
    return None


def render_notes(commits: Sequence[tuple[str, str]]) -> str:
    """Group (sha, subject) pairs by type. PR commits are skipped: GitHub's notes list them.

    Branches merged locally are kept: GitHub does not list them, so they would vanish from the notes.
    """
    groups: dict[str, list[str]] = {title: [] for title, _ in NOTE_GROUPS}
    groups["Other"] = []
    titles = {kind: title for title, kind in NOTE_GROUPS}
    for sha, subject in commits:
        if PR_COMMIT_RE.search(subject):
            continue
        match = COMMIT_RE.match(subject)
        if match:
            scope = f"**{match['scope']}:** " if match["scope"] else ""
            groups[titles.get(match["type"], "Other")].append(f"- {scope}{match['desc']} (`{sha}`)")
        else:
            groups["Other"].append(f"- {subject} (`{sha}`)")
    parts = [f"#### {title}\n" + "\n".join(items) for title, items in groups.items() if items]
    return "### Direct commits\n\n" + "\n\n".join(parts) if parts else ""


def cmd_release_notes(args: argparse.Namespace) -> int:
    tags = git_lines("tag", "--list", "v*", "--merged", args.tag, "--sort=-v:refname")
    prev = previous_tag(args.tag, tags)
    rev = f"{prev}..{args.tag}" if prev else args.tag
    lines = git_lines("log", "--first-parent", "--format=%h%x09%s", rev)
    notes = render_notes([(sha, subject) for sha, _, subject in (line.partition("\t") for line in lines)])
    if notes:
        print(notes)
    return 0


# ---- build ---------------------------------------------------------------------------------

def preset_names() -> list[str]:
    presets = json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8"))
    return [p["name"] for p in presets["configurePresets"] if not p.get("hidden")]


def runtime_patches() -> list[Path]:
    return sorted((ROOT / "patches").glob("*.patch"))


def runtime_stamp() -> str:
    """Identifies the pinned commit of hell2k and our patches, whatever line endings Git gave them."""
    digest = hashlib.sha256("".join(git_lines("rev-parse", f":{HELL2K_DIR.relative_to(ROOT).as_posix()}")).encode())
    for patch in runtime_patches():
        digest.update(patch.read_bytes().replace(b"\r\n", b"\n"))
    return digest.hexdigest()


def need_runtime() -> None:
    """Check out hell2k and apply patches/ inside it, without committing there. Its own build.py then does
    the same for PSPRecomp. Quick when nothing changed."""
    git, stamp = tool("git"), HELL2K_DIR / RUNTIME_STAMP
    if not stamp.is_file() or stamp.read_text().strip() != runtime_stamp():
        print("[build.py] Preparing hell2k", flush=True)
        if stamp.is_file():  # a stash, so that no hand-made edit is lost
            stamp.unlink()
            run([git, "-c", "user.name=bomb2k5-setup", "-c", "user.email=setup@localhost",
                 "stash", "push", "--include-untracked"], cwd=HELL2K_DIR)
        run([git, "submodule", "update", "--init", "--force", str(HELL2K_DIR)])
        if runtime_patches():
            run([git, "apply", "--whitespace=nowarn", *map(str, runtime_patches())], cwd=HELL2K_DIR)
        stamp.write_text(runtime_stamp() + "\n")
    run([sys.executable, "-c", "import build; build.need_framework()"], cwd=HELL2K_DIR)


def emscripten_env() -> dict[str, str]:
    """The environment with emcc in PATH: from there, from EMSDK, or from an emsdk folder in the usual places."""
    env = os.environ.copy()
    if shutil.which("emcc"):
        return env
    places = [env.get("EMSDK"), Path.home() / "tools" / "emsdk", Path.home() / "emsdk", "C:/emsdk", "/opt/emsdk"]
    for sdk in (Path(p) for p in places if p):
        folder = sdk / "upstream" / "emscripten"
        if (folder / "emcmake.py").is_file():
            env["EMSDK"] = str(sdk)
            env["EM_CONFIG"] = str(sdk / ".emscripten")
            env["PATH"] = os.pathsep.join([str(folder), str(sdk / "upstream" / "bin"), env.get("PATH", "")])
            return env
    raise ToolError("Emscripten not found: install emsdk (https://emscripten.org) or set EMSDK")


def cmd_save_patch(args: argparse.Namespace) -> int:
    """Turn what was edited by hand inside hell2k, after the patches already there, into the next patch."""
    if not re.fullmatch(r"[a-z0-9]+(-[a-z0-9]+)*", args.name):
        raise ToolError("the name must look like 'fix-async-polling'")
    git = tool("git")
    number = len(runtime_patches()) + 1
    with tempfile.TemporaryDirectory() as temp:  # an index of its own: hell2k's stays as it was
        env = os.environ | {"GIT_INDEX_FILE": str(Path(temp) / "index")}
        run([git, "read-tree", "HEAD"], cwd=HELL2K_DIR, env=env)
        if runtime_patches():
            run([git, "apply", "--cached", "--whitespace=nowarn", *map(str, runtime_patches())], cwd=HELL2K_DIR, env=env)
        run([git, "add", "--intent-to-add", "--", ".", f":!{RUNTIME_STAMP}"], cwd=HELL2K_DIR, env=env)
        diff = subprocess.run([git, "diff", "--no-ext-diff", "--no-color", "--ignore-submodules=all", "--", ".", f":!{RUNTIME_STAMP}"],
                              cwd=HELL2K_DIR, env=env, capture_output=True, check=True).stdout
    if not diff:
        raise ToolError("nothing was edited in hell2k since the last patch")
    patch = ROOT / "patches" / f"{number:04}-{args.name}.patch"
    patch.parent.mkdir(exist_ok=True)
    patch.write_bytes(diff)
    (HELL2K_DIR / RUNTIME_STAMP).write_text(runtime_stamp() + "\n")
    print(f"[build.py] Wrote {patch}")
    return 0


def build_preset(preset: str, jobs: int = 0, target: str = "") -> Path:
    tool("ninja")
    need_runtime()
    web = preset.endswith("web")
    env = emscripten_env() if web else None
    configure = [tool("cmake"), "--preset", preset]
    if web:
        emcmake = shutil.which("emcmake", path=env["PATH"])
        if not emcmake:
            raise ToolError("emcmake not found beside emcc")
        configure = [emcmake, *configure, "-G", "Ninja"]  # emcmake picks Make by itself on Windows
    run(configure, env=env)
    run([tool("cmake"), "--build", str(BUILD_DIR / preset), *(["--target", target] if target else []),
         *(["-j", str(jobs)] if jobs else [])], env=env)
    return BUILD_DIR / preset


def output_dir(command: Command) -> Path:
    """Where `build <command>` leaves its finished result."""
    return (PRIVATE_DIR if command.private else DIST_DIR) / command.name


def new_output(command: Command) -> Path:
    """The same folder, emptied: it holds only the last build."""
    folder = output_dir(command)
    if folder.exists():
        try:
            shutil.rmtree(folder)
        except PermissionError as exc:
            raise ToolError(f"cannot replace {folder}: close the program that uses it ({exc})") from exc
    folder.mkdir(parents=True)
    return folder


def package_name(system: str, machine: str, variant: str = "") -> str:
    """The name players see: bomb2k5-1.2.3-windows-x64. A variant is written only when it is not for them."""
    return "-".join(filter(None, (NAME, project_version(), system, machine, variant)))


def cmd_build_native(args: argparse.Namespace, preset: str = "native") -> int:
    """The release build also makes the package: it takes seconds, and shows at once if the program works only here."""
    built = build_preset(preset, args.jobs)
    output = new_output(args.entry)
    folder = output / NAME
    run([tool("cmake"), "--install", str(built), "--prefix", str(folder)])
    if publish_check.main([str(folder)]) != 0:
        raise ToolError(f"{folder} must not be published")
    if preset == "native":
        if (ROOT / "LICENSE").is_file():
            # tar.gz on Linux, as people expect there. Both keep the permission to start the program.
            kind = "gztar" if SYSTEM == "linux" else "zip"
            archive = shutil.make_archive(str(output / package_name(SYSTEM, MACHINE)), kind, output, NAME)
            print(f"[build.py] Packaged {archive}")
        elif os.environ.get("CI"):
            raise ToolError("LICENSE is missing: add it before packaging anything")
        else:
            print("[build.py] SKIPPED the package: add a LICENSE file first")
    print(f"[build.py] Built {folder}")
    return 0


# Page files that come from hell2k: name in the site -> name there. patches/ prepares some of them for this game.
WEB_FROM_HELL2K = {"video.js": "scripts/webcodecs_video.js", "coi-serviceworker.js": "scripts/coi-serviceworker.js",
                   "memory_card.js": "scripts/memory_card.js", "portal.css": "styles/portal.css"}


def stage_page(folder: Path) -> None:
    """The page without the program: config/web-portal.json fills in the names and picks the theme."""
    config = json.loads((ROOT / "config" / "web-portal.json").read_text(encoding="utf-8"))
    config["memoryCardSync"] = bool(config["relayUrl"])
    theme = (ROOT / "web" / "themes" / f"{config['theme']}.css").read_text(encoding="utf-8")
    config["themeColor"] = re.search(r"--bg: (#\w+)", theme).group(1)
    page = (ROOT / "web" / "index.html").read_text(encoding="utf-8")
    values = {key: str(value).lower() if isinstance(value, bool) else html.escape(str(value)) for key, value in config.items()}
    page = re.sub(r"@(\w+)@", lambda match: values[match[1]], page)
    folder.mkdir(parents=True, exist_ok=True)
    for path in (ROOT / "web").iterdir():
        if path.is_file():
            shutil.copy2(path, folder)
    shutil.copy2(ROOT / "media" / "logo.svg", folder / "icon.svg")
    (folder / "index.html").write_text(page, encoding="utf-8", newline="\n")
    (folder / "theme.css").write_text(theme, encoding="utf-8", newline="\n")
    for name, source in WEB_FROM_HELL2K.items():
        shutil.copy2(HELL2K_DIR / "web" / source, folder / name)
    shutil.copy2(ROOT / "config" / "controls.json", folder)


def cmd_build_web(args: argparse.Namespace) -> int:
    """The site: the program, the page and the licenses. The player's copy of the game stays on their device."""
    built = build_preset("web", args.jobs, target="bomb2k5_web")
    folder = new_output(args.entry)
    stage_page(folder)
    for path in (built / "bomb2k5.js", built / "bomb2k5.wasm", ROOT / "LICENSE", ROOT / "THIRD_PARTY_LICENSES.md"):
        shutil.copy2(path, folder)
    shutil.copy2(HELL2K_DIR / "THIRD_PARTY_LICENSES.md", folder / "THIRD_PARTY_LICENSES-hell2k.md")
    if publish_check.main([str(folder)]) != 0:
        raise ToolError(f"{folder} must not be published")
    print(f"[build.py] Built {folder}")
    return 0


# ---- android -------------------------------------------------------------------------------

SIGNING_FILE = Path.home() / f".{NAME}-signing" / "signing.properties"  # the owner's key, never in the repository
ANDROID_ABIS = {"arm64-v8a": "arm64", "x86_64": "x64"}  # phones, emulator


def find_android_sdk() -> Path:
    places = [os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT"), Path.home() / "tools" / "android-sdk",
              Path.home() / "Android" / "Sdk", Path.home() / "Library" / "Android" / "sdk",
              Path(os.environ.get("LOCALAPPDATA", Path.home())) / "Android" / "Sdk"]
    for place in (Path(p) for p in places if p):
        if (place / "platforms").is_dir():
            return place
    raise ToolError("Android SDK not found: install it (https://developer.android.com/studio) or set ANDROID_HOME")


def find_java() -> Path:
    """A JDK 21, which Gradle needs, even when JAVA_HOME is another one."""
    exe = "java.exe" if os.name == "nt" else "java"
    places = [Path(os.environ[n]) for n in ("JAVA_HOME_21_X64", "JAVA_HOME_21_ARM64", "JAVA_HOME") if os.environ.get(n)]
    for folder in (Path("C:/Program Files/Microsoft"), Path("C:/Program Files/Eclipse Adoptium"), Path("C:/Program Files/Java"),
                   Path("/usr/lib/jvm"), Path("/Library/Java/JavaVirtualMachines")):
        if folder.is_dir():
            places += [p for child in sorted(folder.glob("*21*")) for p in (child, child / "Contents" / "Home")]
    for place in places:
        release = place / "release"
        if (place / "bin" / exe).is_file() and release.is_file() and 'JAVA_VERSION="21' in release.read_text(errors="replace"):
            return place
    raise ToolError("JDK 21 not found: install it (https://adoptium.net) or point JAVA_HOME to it")


def signing_values() -> dict[str, str]:
    """SIGNING_FILE as the environment variables that Gradle reads. Variables already set, as in CI, win."""
    names = [f"{NAME}.android.{n}" for n in ("keystore.path", "keystore.password", "key.alias", "key.password")]
    if names[0].upper().replace(".", "_") in os.environ or not SIGNING_FILE.is_file():
        return {}
    lines = [line.partition("=") for line in SIGNING_FILE.read_text(encoding="utf-8-sig").splitlines()]
    values = {name.strip(): value.strip() for name, _, value in lines}
    missing = [name for name in names if not values.get(name)]
    if missing:
        raise ToolError(f"{SIGNING_FILE} has no value for: {', '.join(missing)}")
    keystore = SIGNING_FILE.parent / values[names[0]]  # a full path also works
    if not keystore.is_file():
        raise ToolError(f"{SIGNING_FILE}: {keystore} not found")
    values[names[0]] = str(keystore)
    return {name.upper().replace(".", "_"): values[name] for name in names}


def cmd_build_android(args: argparse.Namespace, kind: str = "debug") -> int:
    abis = args.abis.split(",")
    if not set(abis) <= set(ANDROID_ABIS):
        raise ToolError(f"--abis accepts {', '.join(ANDROID_ABIS)}")
    need_runtime()
    sdk = find_android_sdk()
    env = os.environ | {"ANDROID_HOME": str(sdk), "ANDROID_SDK_ROOT": str(sdk), "JAVA_HOME": str(find_java())}
    if kind == "release":
        env |= signing_values()  # not on the command line, where other programs could read them
    project = ROOT / "android"
    made = project / "app" / "build" / "outputs" / "apk" / kind
    if made.exists():
        shutil.rmtree(made)  # never take an older one
    run([str(project / ("gradlew.bat" if os.name == "nt" else "gradlew")), f"assemble{kind.capitalize()}",
         f"-P{NAME}.abis={args.abis}"], cwd=project, env=env)
    apks = list(made.glob("*.apk"))
    if len(apks) != 1:
        raise ToolError(f"expected one APK in {made}, found {len(apks)}")
    if publish_check.main([str(apks[0])]) != 0:
        raise ToolError(f"{apks[0]} must not be published")
    with zipfile.ZipFile(apks[0]) as z:
        if "assets/LICENSE" not in z.namelist():
            raise ToolError("the licenses are missing from the APK")
    variant = "debug" if kind == "debug" else "unsigned" if "unsigned" in apks[0].name else ""
    target = new_output(args.entry) / f"{package_name('android', '-'.join(ANDROID_ABIS[a] for a in abis), variant)}.apk"
    shutil.copy2(apks[0], target)
    print(f"[build.py] Built {target}")
    return 0


# ---- check ---------------------------------------------------------------------------------

def cmd_legal(args: argparse.Namespace) -> int:
    return publish_check.main(args.paths)


def cmd_python_tests(_args: argparse.Namespace) -> int:
    run([sys.executable, "-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py"])
    return 0


def cmd_cpp_tests(args: argparse.Namespace) -> int:
    out = build_preset("native", args.jobs)  # always: an old test program would pass for new code
    run([tool("ctest"), "--test-dir", str(out), "--output-on-failure", "--no-tests=error"])
    return 0


# ---- run -----------------------------------------------------------------------------------

def cmd_check_web(args: argparse.Namespace) -> int:
    folder = build_preset("web", args.jobs, target="bomb2k5_jit_tests")
    run([tool("node"), str(folder / "bomb2k5_jit_tests.js")])
    return 0


def cmd_run_native(args: argparse.Namespace) -> int:
    program = DIST_DIR / SYSTEM / NAME / (f"{NAME}.exe" if os.name == "nt" else NAME)
    if not program.is_file():
        raise ToolError(f"no {SYSTEMS[SYSTEM]} build yet: use 'build.py chain build-run-{SYSTEM}'")
    made = datetime.datetime.fromtimestamp(program.stat().st_mtime)
    print(f"[build.py] Starting the build of {made:%Y-%m-%d %H:%M}")
    run([str(program), *args.args])
    return 0


def find_iso() -> Path:
    """The only ISO in .references/ with the right disc ID."""
    for path in sorted((ROOT / ".references").rglob("*.iso")):
        if disc.disc_id(path) == disc.DISC_ID:
            return path
    raise ToolError(f"no ISO of {disc.DISC_ID} in .references/: put your own copy there")


def cmd_run_headless(args: argparse.Namespace, web: bool = False) -> int:
    """Boot the player's own copy without a window. Pictures and saves go to work/."""
    built = build_preset("web" if web else "native", target="bomb2k5_headless")
    folder = WORK_DIR / "disc"
    if not (folder / "PSP_GAME" / "SYSDIR" / "BOOT.BIN").is_file():
        print(f"[build.py] Extracted {disc.extract(find_iso(), folder)} files into {folder}")
    for name in ("ms0", "frames"):
        (WORK_DIR / name).mkdir(parents=True, exist_ok=True)
    program = [str(built / ("bomb2k5_headless.exe" if os.name == "nt" else "bomb2k5_headless"))]
    if web:
        program = [tool("node"), str(built / "bomb2k5_headless.js")]
    run([*program, "--disc", str(folder), "--ms", str(WORK_DIR / "ms0"),
         "--dump", str(WORK_DIR / "frames" / "frame"), *args.args])
    return 0


# Static server with COOP/COEP and HTTP Range.

def parse_range(header: str, size: int) -> tuple[int, int] | None:
    """Single 'bytes=' range as inclusive (start, end), or None when it cannot be satisfied."""
    match = re.fullmatch(r"bytes=(\d*)-(\d*)", header.strip())
    if not match or match.groups() == ("", ""):
        return None
    first, last = match.groups()
    if not first:  # suffix form: the last N bytes
        start, end = max(size - int(last), 0), size - 1
    else:
        start, end = int(first), min(int(last) if last else size - 1, size - 1)
    return (start, end) if start <= end else None


class CoiRangeHandler(http.server.SimpleHTTPRequestHandler):
    """Static files with the headers SharedArrayBuffer needs, plus byte ranges for large images."""

    remaining: int | None = None

    def end_headers(self) -> None:
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def send_head(self):  # type: ignore[override]
        self.remaining = None
        path = self.translate_path(self.path)
        header = self.headers.get("Range")
        if not header or not os.path.isfile(path):
            return super().send_head()
        size = os.path.getsize(path)
        span = parse_range(header, size)
        if span is None:
            self.send_response(416)
            self.send_header("Content-Range", f"bytes */{size}")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return None
        start, end = span
        source = open(path, "rb")
        source.seek(start)
        self.remaining = end - start + 1
        self.send_response(206)
        self.send_header("Content-Type", self.guess_type(path))
        self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        self.send_header("Content-Length", str(self.remaining))
        self.end_headers()
        return source

    def copyfile(self, source, outputfile) -> None:  # type: ignore[override]
        if self.remaining is None:
            super().copyfile(source, outputfile)
            return
        while self.remaining > 0:
            chunk = source.read(min(self.remaining, 64 * 1024))
            if not chunk:
                break
            outputfile.write(chunk)
            self.remaining -= len(chunk)


class ExclusiveServer(http.server.ThreadingHTTPServer):
    # On Windows, address reuse would let two servers share a port and answer at random.
    allow_reuse_address = os.name != "nt"
    request_queue_size = 64  # with the usual 5, two pages that open together lose some of their files


def lan_addresses() -> list[str]:
    try:
        infos = socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET)
    except OSError:
        return []
    return sorted({str(i[4][0]) for i in infos if not str(i[4][0]).startswith("127.")})


def tailscale_names() -> list[str]:
    """How the other devices of the owner's Tailscale network call this computer, if it is in one."""
    program = shutil.which("tailscale")
    if not program:
        return []
    try:
        status = subprocess.run([program, "status", "--json"], capture_output=True, text=True, encoding="utf-8", timeout=8)
        me = json.loads(status.stdout).get("Self") or {}
    except (OSError, subprocess.TimeoutExpired, ValueError):
        return []
    names = [str(me.get("DNSName") or "").rstrip("."), *(ip for ip in me.get("TailscaleIPs") or [] if ":" not in ip)]
    return [name for name in names if name]


def cmd_run_dev(args: argparse.Namespace) -> int:
    """Vite: the page reloads while you edit it. With --lan over HTTPS, which browsers want before giving threads to other devices."""
    folder = Path(args.dir).resolve()
    if not (folder / "index.html").is_file():
        raise ToolError(f"no index.html in {folder}: build the web target first or pass --dir")
    if not (ROOT / "node_modules").is_dir():
        run([tool("npm"), "ci"])
    hosts = ["localhost", *(tailscale_names() + lan_addresses() if args.lan else [])]
    for host in dict.fromkeys(hosts):
        print(f"[build.py] {'https' if args.lan else 'http'}://{host}:{args.port}/")
    if args.lan:
        print("[build.py] The certificate is made here: accept the browser's warning once.")
    print("[build.py] Ctrl+C stops the server.", flush=True)
    env = os.environ | {"BOMB2K5_WEB_DIR": str(folder), "BOMB2K5_PYTHON": sys.executable, "BOMB2K5_HTTPS": "1" if args.lan else "0"}
    command = [tool("node"), str(ROOT / "node_modules" / "vite" / "bin" / "vite.js"), "--config", str(ROOT / "vite.config.mjs"),
               "--port", str(args.port), "--host", "0.0.0.0" if args.lan else "localhost"]
    try:
        return subprocess.run(command, cwd=ROOT, env=env).returncode
    except KeyboardInterrupt:
        return 0


def cmd_run_web(args: argparse.Namespace) -> int:
    folder = Path(args.dir).resolve()
    if not (folder / "index.html").is_file():
        raise ToolError(f"no index.html in {folder}: build the web target first or pass --dir")
    mimetypes.add_type("application/wasm", ".wasm")
    mimetypes.add_type("text/javascript", ".mjs")
    handler = functools.partial(CoiRangeHandler, directory=str(folder))
    try:
        server = ExclusiveServer(("0.0.0.0" if args.lan else "127.0.0.1", args.port), handler)
    except OSError as exc:
        raise ToolError(f"cannot listen on port {args.port} ({exc}): pass --port <number>") from exc
    with server:
        for host in ["localhost", *(lan_addresses() if args.lan else [])]:
            print(f"[build.py] http://{host}:{args.port}/")
        if args.lan:
            print("[build.py] Over plain HTTP, browsers allow SharedArrayBuffer only on localhost. For other devices: run dev-lan.")
        print("[build.py] Ctrl+C stops the server.", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
    return 0


# ---- install & project ---------------------------------------------------------------------

# Program -> how to install it on (windows, macos, linux with apt).
TOOLS = {
    "git": ("winget install Git.Git", "xcode-select --install", "sudo apt install git"),
    "cmake": ("winget install Kitware.CMake", "brew install cmake", "sudo apt install cmake"),
    "ninja": ("winget install Ninja-build.Ninja", "brew install ninja", "sudo apt install ninja-build"),
}
COMPILERS = ("g++", "clang++", "cl")
COMPILER_HELP = ("winget install BrechtSanders.WinLibs.POSIX.UCRT", "xcode-select --install", "sudo apt install g++")


def cmd_install_tools(_args: argparse.Namespace) -> int:
    """Only shows the commands: changing the computer stays the person's choice."""
    column = {"windows": 0, "macos": 1}.get(SYSTEM, 2)
    missing = [(name, how[column]) for name, how in TOOLS.items() if not shutil.which(name)]
    if not any(map(shutil.which, COMPILERS)):
        missing.append(("C++ compiler", COMPILER_HELP[column]))
    for name, how in missing:
        print(f"[build.py] missing {name}: {how}")
    if missing:
        print("[build.py] Then open a new terminal, so that it sees the new programs.")
        return 1
    print("[build.py] Every required tool is installed.")
    return 0


def cmd_info(_args: argparse.Namespace) -> int:
    print(f"[build.py] {NAME} {project_version()} on {SYSTEM}-{MACHINE}")
    print(f"    {'python':<8} {platform.python_version()}")
    for name in ("git", "cmake", "ninja", "g++", "clang++", "emcc", "node", "bun"):
        print(f"    {name:<8} {tool_version(name)}")
    print(f"    presets  {', '.join(preset_names())}")
    return 0


# ---- the commands --------------------------------------------------------------------------

def jobs_option(p: argparse.ArgumentParser) -> None:
    p.add_argument("-j", "--jobs", type=int, default=0, help="Parallel compile jobs (default: Ninja decides)")


def abis_option(p: argparse.ArgumentParser) -> None:
    p.add_argument("--abis", default="arm64-v8a", help="arm64-v8a for phones, x86_64 for the emulator, or both with a comma")


def program_args(p: argparse.ArgumentParser) -> None:
    p.add_argument("args", nargs="*", help="Passed to the program; put -- before options")


def dev_options(p: argparse.ArgumentParser, lan: bool = False) -> None:
    p.add_argument("--dir", default=str(DIST_DIR / "web"))
    p.add_argument("--port", type=int, default=DEV_PORT)
    p.set_defaults(lan=lan)


def web_options(p: argparse.ArgumentParser) -> None:
    p.add_argument("--dir", default=str(DIST_DIR / "web"))
    p.add_argument("--port", type=int, default=SERVE_PORT)
    p.add_argument("--lan", action="store_true", help="Let other devices on the network connect")


def paths_argument(p: argparse.ArgumentParser) -> None:
    p.add_argument("paths", nargs="*", help="Built folders or archives (.zip, .apk) to inspect instead of the repo")


def tag_argument(p: argparse.ArgumentParser) -> None:
    p.add_argument("tag")


PRIVATE_MARK = "(! Do not redistribute)"


@dataclass(frozen=True)
class Command:
    name: str
    label: str
    func: Callable[[argparse.Namespace], int] | None = None
    options: Callable[[argparse.ArgumentParser], None] | None = None
    chain: tuple[str, ...] = ()  # existing commands, run in order until one fails; used instead of func
    private: bool = False  # contains game data or code made from it: never published
    internal: bool = False  # used by workflows, scripts or debugging: last in the menu, without a number
    systems: tuple[str, ...] = ()  # systems where it works, when not all: ("macos",)

    def title(self, category: str) -> str:
        mark = f"{PRIVATE_MARK} " if self.private else ""
        if self.internal:  # their section mixes categories, so the category stands out
            return f"{category.upper()} - {mark}{self.label}"
        return mark + (self.label if category == "chain" else f"{category.capitalize()} - {self.label}")


def per_system(name: str, label: str, func: Callable | None = None, options: Callable | None = None,
               chain: tuple[str, ...] = ()) -> list[Command]:
    """The same command for each desktop system. Each works only there, and the menu shows only yours."""
    result = []
    for system, title in SYSTEMS.items():
        target = f"{title} {MACHINE.replace('arm', 'ARM')}" if system == SYSTEM else title
        result.append(Command(name.format(system), label.format(target), func, options,
                              tuple(step.format(system) for step in chain), systems=(system,)))
    return result


# In "build", labels are the job names of the pipeline: "Windows x64" is the job "Build - Windows x64".
# Put the longer variants further down. Chains join the commands above them, and only call those.
COMMANDS: dict[str, list[Command]] = {
    "build": [
        *per_system("{}", "{}", cmd_build_native, jobs_option),
        *per_system("{}-debug", "{} + debug",
                    functools.partial(cmd_build_native, preset="native-debug"), jobs_option),
        Command("web", "Web", cmd_build_web, jobs_option),
        Command("android", "Android", functools.partial(cmd_build_android, kind="release"), abis_option),
        Command("android-debug", "Android + debug", cmd_build_android, abis_option),
    ],
    "run": [
        *per_system("{}", "{}", cmd_run_native, program_args),
        Command("headless", "Headless boot of your own copy", cmd_run_headless, program_args),
        Command("headless-web", "Headless boot in WebAssembly (Node)",
                functools.partial(cmd_run_headless, web=True), program_args),
        Command("web", "Web", cmd_run_web, web_options),
        Command("dev", "Web dev (Vite)", cmd_run_dev, dev_options),
        Command("dev-lan", "Web dev + network and Tailscale", cmd_run_dev, functools.partial(dev_options, lan=True)),
    ],
    "install": [
        Command("tools", "Find missing tools", cmd_install_tools),
    ],
    "check": [
        Command("legal", "Legal", cmd_legal, paths_argument),
        Command("python", "Python tests", cmd_python_tests),
        Command("cpp", "C++ tests", cmd_cpp_tests, jobs_option),
        Command("web", "WebAssembly translator (Node)", cmd_check_web, jobs_option),
    ],
    "project": [
        Command("info", "Info", cmd_info),
        Command("icons", "Regenerate Windows and Android icons from media/logo.svg", lambda _args: icons.main([])),
        Command("bump-patch", "Version + fix", lambda _args: cmd_bump("patch")),
        Command("bump-minor", "Version + feature", lambda _args: cmd_bump("minor")),
        Command("save-patch", "Save edits to hell2k as a patch", cmd_save_patch,
                lambda p: p.add_argument("name"), internal=True),
        Command("check-version", "Tag matches VERSION, for the release workflow", cmd_check_version,
                tag_argument, internal=True),
        Command("release-notes", "Changes without a pull request, for the release workflow",
                cmd_release_notes, tag_argument, internal=True),
    ],
    "chain": [
        # "for-testing", "for-release" and "for-private" come from config/build-for.json.
        *per_system("build-run-{}", "Run fresh {} build", chain=("build {}", "run {}")),
        Command("build-run-web", "Run fresh Web build", chain=("build web", "run web")),
        Command("check-all", "All checks", chain=("check legal", "check python", "check cpp")),
    ],
}


# Which builds go together is in config/build-for.json, easy to change by hand. What each build is, and
# whether it is private, stays in the code: a wrong list can never publish game data.
BUILD_FOR = ROOT / "config" / "build-for.json"
BUILD_FOR_LOCAL = ROOT / "config" / "build-for.local.json"  # gitignored; may change only "testing"
GROUPS = {  # name -> (label, steps before the builds)
    "testing": ("Testing builds", ()),
    "release": ("Release builds", ("chain check-all",)),
    "private": ("All private builds", ()),
}


def read_groups(path: Path, allowed: Sequence[str]) -> dict[str, list[str]]:
    if not path.is_file():
        return {}
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        raise ToolError(f"{path.name} is not valid JSON: {exc}") from exc
    if not isinstance(data, dict) or not all(
            isinstance(v, list) and all(isinstance(n, str) for n in v) for v in data.values()):
        raise ToolError(f'{path.name} must look like {{"testing": ["windows"]}}')
    for name in data:
        if name not in allowed:
            raise ToolError(f"{path.name}: '{name}' is not allowed here (only: {', '.join(allowed)})")
    return data


def group_commands(groups: dict[str, list[str]], builds: Sequence[Command]) -> list[Command]:
    known = {b.name: b for b in builds}
    result = []
    for group, (label, before) in GROUPS.items():
        names = groups.get(group, [])
        for name in names:
            if name not in known:
                raise ToolError(f"build-for: '{name}' in '{group}' is not a build (known: {', '.join(known)})")
            if known[name].private != (group == "private"):
                kind = "private" if known[name].private else "public"
                raise ToolError(f"build-for: '{name}' is a {kind} build, it cannot be in '{group}'")
        if names:
            result.append(Command(f"for-{group}", label, chain=(*before, *(f"build {name}" for name in names)),
                                  private=group == "private"))
    return result


def all_commands() -> dict[str, list[Command]]:
    """COMMANDS plus the groups of build-for.json. Chains go from the shortest to the longest."""
    groups = read_groups(BUILD_FOR, list(GROUPS)) | read_groups(BUILD_FOR_LOCAL, ["testing"])
    chains = [*COMMANDS["chain"], *group_commands(groups, COMMANDS["build"])]
    sizes = {f"chain {c.name}": len(c.chain) for c in chains}
    return {**COMMANDS, "chain": sorted(chains, key=lambda c: sum(sizes.get(step, 1) for step in c.chain))}


def find_command(step: str) -> Command:
    category, name = step.split()
    return next(c for c in all_commands()[category] if c.name == name)


def works_here(command: Command) -> bool:
    return not command.systems or SYSTEM in command.systems


def possible_steps(steps: Sequence[str]) -> list[str]:
    """The steps this system can do. Empty when it can do none of the builds: checks alone make nothing."""
    possible = [s for s in steps if works_here(find_command(s))]
    builds = [s for s in steps if s.startswith("build ")]
    return possible if not builds or any(s in possible for s in builds) else []


def describe(steps: Sequence[str]) -> str:
    """'BUILD > RUN', or with names when they differ: 'CHECK all > BUILD windows + android'."""
    parts: list[tuple[str, list[str]]] = []
    for step in steps:
        category, name = step.split()
        if category == "chain":  # "chain check-all" reads as "CHECK all"
            category, _, name = name.partition("-")
        if parts and parts[-1][0] == category:
            parts[-1][1].append(name)
        else:
            parts.append((category, [name]))
    if len(parts) > 1 and len({name for _, names in parts for name in names}) == 1:
        return " > ".join(category.upper() for category, _ in parts)
    return " > ".join(f"{category.upper()} {' + '.join(names)}" for category, names in parts)


def run_chain(steps: Sequence[str]) -> int:
    todo = possible_steps(steps)
    skipped = [s for s in steps if s not in todo]
    if not todo:
        raise ToolError(f"nothing here can be built on {SYSTEM}: {', '.join(steps)}")
    for i, step in enumerate(todo, 1):
        print(f"[build.py] === {i}/{len(todo)}: {step} ===", flush=True)
        code = main(step.split())
        if code != 0:
            print(f"[build.py] Stopped at '{step}'.", file=sys.stderr)
            return code
    for step in skipped:
        print(f"[build.py] SKIPPED {step}: not possible on {SYSTEM}")
    return 0


# ---- menu & command line -------------------------------------------------------------------

def in_menu(command: Command) -> bool:
    return works_here(command) and (not command.chain or bool(possible_steps(command.chain)))


def menu_sections() -> dict[str, list[Command]]:
    """What a person can do on this system, by category."""
    return {category: [c for c in commands if in_menu(c) and not c.internal]
            for category, commands in all_commands().items()}


def menu_entries() -> dict[str, tuple[str, Command]]:
    """Number -> (category, command). First digit: category. Second: position in it, at most nine."""
    return {f"{digit}{position}": (category, command)
            for digit, (category, commands) in enumerate(menu_sections().items(), 1)
            for position, command in enumerate(commands, 1)}


def print_menu() -> None:
    sections: dict[str, list[tuple[str, str, Command]]] = {}  # title -> (number, category, command)
    for number, (category, command) in menu_entries().items():
        sections.setdefault(category, []).append((number, category, command))
    # Last and without a number: they are not for people, but nothing exists that the menu does not show.
    sections["internal"] = [("--", category, c) for category, commands in all_commands().items()
                            for c in commands if c.internal and in_menu(c)]
    print(f"\n=== {NAME} {project_version()} ===")
    for title, rows in sections.items():
        if not rows:
            continue
        print(f"\n  {title.upper()}")
        titles = [c.title(category) for _, category, c in rows]
        wide = max(map(len, titles))
        texts = [f"{name:<{wide}}   {describe(possible_steps(c.chain))}" if c.chain else name
                 for name, (_, _, c) in zip(titles, rows)]
        column = max(40, *map(len, texts))  # the same column everywhere, unless a chain is longer
        for (number, category, command), text in zip(rows, texts):
            print(f"  {number}  {text:<{column}}   build.py {category} {command.name}")
    print("\n   q  Quit")


def run_menu(input_fn: Callable[[str], str] = input, dispatch: Callable[[list[str]], int] | None = None) -> int:
    dispatch = dispatch or main
    while True:
        print_menu()
        try:
            choice = input_fn("> ").strip().lower()
        except (EOFError, KeyboardInterrupt):
            return 0
        if choice in ("q", "quit", "exit", ""):
            return 0
        entry = menu_entries().get(choice)
        if entry:
            dispatch([entry[0], entry[1].name])
        else:
            print("Pick a number from the list, or q.")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="build.py", description=f"{NAME} (no arguments: menu)")
    categories = parser.add_subparsers(dest="category", metavar="category")
    for category, commands in all_commands().items():
        group = categories.add_parser(category, help=", ".join(c.name for c in commands))
        names = group.add_subparsers(dest="command", metavar="command", required=True)
        for command in commands:
            text = command.title(category) + (f": {describe(command.chain)}" if command.chain else "")
            p = names.add_parser(command.name, help=text, description=text)
            if command.options:
                command.options(p)
            func = command.func or (lambda _args, steps=command.chain: run_chain(steps))
            p.set_defaults(func=func, entry=command)
    return parser


def main(argv: list[str] | None = None) -> int:
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="replace")
    argv = sys.argv[1:] if argv is None else argv
    try:
        if not argv:
            return run_menu()
        if len(argv) == 1 and argv[0] in COMMANDS:
            for command in all_commands()[argv[0]]:
                print(f"  build.py {argv[0]} {command.name:<20} {command.title(argv[0])}")
            return 2  # nothing was done: a workflow that forgot the name must not pass
        args = build_parser().parse_args(argv)
        if not works_here(args.entry):
            raise ToolError(f"'{' '.join(argv[:2])}' works only on {', '.join(args.entry.systems)}, this is {SYSTEM}")
        return args.func(args)
    except ToolError as exc:
        print(f"[build.py] {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("\n[build.py] Interrupted.", file=sys.stderr)
        return 130


if __name__ == "__main__":
    raise SystemExit(main())
