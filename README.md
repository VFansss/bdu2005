![bomb2k5 — Cross-platform PSP runtime for Smart Bomb with full touch and mouse gameplay](media/banner.svg)

[![Play in your browser](https://img.shields.io/badge/%E2%96%B6%20play-in%20your%20browser-B43A35?style=for-the-badge)](https://vfansss.github.io/bomb2k5/)
[![Play on Windows](https://img.shields.io/badge/play-Windows-0078D6?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/VFansss/bomb2k5/releases)
[![Play on Android](https://img.shields.io/badge/play-Android-3DDC84?style=for-the-badge&logo=android&logoColor=black)](https://github.com/VFansss/bomb2k5/releases)
![macOS & Linux incoming](https://img.shields.io/badge/macOS%20%26%20Linux-incoming-6E7681?style=for-the-badge)
[![Build from source](https://img.shields.io/badge/build-from%20source-E6AB27?style=for-the-badge)](BUILDING.md)
[![Touch commands](https://img.shields.io/badge/play-touch%20%26%20mouse-B43A35?style=for-the-badge)](docs/TOUCH.md)
[![Compatibility tracker](https://img.shields.io/badge/compatibility-tracker-2A1C04?style=for-the-badge)](docs/COMPATIBILITY.md)
[![Support on PayPal](https://img.shields.io/badge/support-PayPal-0070BA?style=for-the-badge)](https://paypal.me/VFansss)

[![CI](https://github.com/VFansss/bomb2k5/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/VFansss/bomb2k5/actions/workflows/ci.yml)
[![License: AGPL-3.0-only](https://img.shields.io/badge/license-AGPL--3.0--only-B43A35)](LICENSE)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![WebAssembly and WebGL 2](https://img.shields.io/badge/WebAssembly-WebGL%202-654FF0?logo=webassembly&logoColor=white)
![Dynamic JIT: WASM and ARM64](https://img.shields.io/badge/dynamic%20JIT-WASM%20%7C%20ARM64-654FF0)
![SDL3](https://img.shields.io/badge/SDL-3-1D4F91)
![Platforms: Web, Windows, Android](https://img.shields.io/badge/platforms-Web%20%7C%20Windows%20%7C%20Android-B43A35)
![Original assets: 0 bytes](https://img.shields.io/badge/original%20assets-0%20bytes-18A838)

| Main menu | Options |
| :---: | :---: |
| ![Smart Bomb main menu running in bomb2k5](media/screenshots/screenshot-1.png) | ![The game's OPTIONS menu with frame rate, FPS counter, resolution and full screen added](media/screenshots/screenshot-2.png) |
| Gears | Mirrors |
| ![Gears and belts puzzle running in bomb2k5](media/screenshots/screenshot-3.png) | ![Laser and mirrors puzzle running in bomb2k5](media/screenshots/screenshot-4.png) |
| Circuit | Marbles |
| ![Coloured wires puzzle running in bomb2k5](media/screenshots/screenshot-5.png) | ![Marble maze puzzle running in bomb2k5](media/screenshots/screenshot-6.png) |

*Screenshots of **bomb2k5** running with a user-supplied copy of Smart Bomb (`ULUS-10016`).*

**bomb2k5** is an independent, open-source preservation project for the 2005 PlayStation Portable puzzle game ***Smart Bomb*** (`ULUS-10016`). Built on top of the portable C++20 PSP runtime of [hell2k](https://github.com/VFansss/hell2k), it runs natively in the browser, on Windows, and on Android — with **full touch and mouse gameplay** added directly on top of a game originally designed only for PSP buttons.

| Field | Value |
| :--- | :--- |
| **Target Original** | *Smart Bomb* (`ULUS-10016`, USA) |
| **Play Online** | <https://vfansss.github.io/bomb2k5/> |
| **Downloads** | [GitHub Releases](https://github.com/VFansss/bomb2k5/releases) (Windows ZIP & Android APK) |
| **License** | [AGPL-3.0-only](LICENSE) (with MIT-licensed JIT in `src/jit/`): see [Credits, Third-Party Libraries & Licensing](#credits-third-party-libraries--licensing) |
| **Repository** | <https://github.com/VFansss/bomb2k5> |
| **Platforms** | Web (`WebAssembly` + `WebGL 2`), Windows (`SDL3` + `OpenGL 3.3`), Android (`SDL3` + `GLES 3`), macOS / Linux later (from source, not checked for now) |
| **Original Assets** | `0 bytes` — Bring Your Own ISO |

> [!IMPORTANT]
> **Legal & Copyright Notice**: This repository, the GitHub Pages web build, and every GitHub Release contain **zero copyrighted game files, binaries, assets, audio, movies, or generated game code**. You must supply your own legally obtained ISO of the supported USA edition (**`ULUS-10016`**). All ISO-derived files stay strictly local on your device.
>
> **bomb2k5** is an unofficial, independent fan preservation project and is not affiliated with, sponsored by, or endorsed by any original publisher, developer, or rights holder.

---

## Table of Contents

- [Full Touch & Mouse Gameplay](#full-touch--mouse-gameplay)
- [Legal & Copyright (Zero Game Code Policy)](#legal--copyright-zero-game-code-policy)
- [How to Play](#how-to-play)
  - [Play in Your Browser](#play-in-your-browser)
  - [Windows & Android](#windows--android)
  - [Controls](#controls)
  - [Extra Options & Shareable Bomb Seeds](#extra-options--shareable-bomb-seeds)
- [Runtime Modes](#runtime-modes)
- [Savedata](#savedata)
- [Building from Source](#building-from-source)
- [Support the Project](#support-the-project)
- [Credits, Third-Party Libraries & Licensing](#credits-third-party-libraries--licensing)
- [Documentation](#documentation)

---

## Full Touch & Mouse Gameplay

*Smart Bomb* was built in 2005 strictly for PSP buttons, yet its tactile defusal puzzles feel like they were born for a touchscreen and a mouse. **bomb2k5** makes the entire game playable with a finger or a mouse — on **Android, Web, and Windows**:

- **Direct interaction on the 3D scene:** navigate every menu and pause screen, slide the volume bars, spin the 3D bomb to pick a module, rotate tiles in *Wires*, aim and drag mirrors in *Mirrors*, tilt the board in *Balls*, pull rods in *Detonator Rods*, swap cards in *Robot*, flip switches in *Train*, guide the bot in *Maze Chase*, slide the reflector in *Deflector*, trace the rail in *Detonator Lasers*, tap the lamps in *Follow Sequence*, and steer directly in *Evasion*.
- **Smart auto-hiding on-screen controls:** wherever direct touch works, the virtual PSP buttons fade out automatically after a few taps so you get a clean, unobstructed view of the bomb; the rest of the game stays seamlessly playable with the on-screen touch overlay, keyboard, or gamepad.
- **Same experience everywhere:** touch on a phone or tablet and mouse on desktop share the exact same projection engine.

See [`docs/TOUCH.md`](docs/TOUCH.md) for the complete per-minigame touch and mouse guide.

---

## Legal & Copyright (Zero Game Code Policy)

**bomb2k5 does not contain, host, or distribute any copyrighted material.** Like open-source emulators and clean-room runtimes, every public artifact stays 100% legally clean:

- **0 bytes of game data:** No ISOs, `BOOT.BIN`, `EBOOT.BIN`, `.prx`, `.psp` archives, `.pmf` movies, audio, textures, saves, or decryption keys exist anywhere in this repository, GitHub Pages, or GitHub Releases.
- **0 bytes of translated game code in every public build:** Every published build (GitHub Pages, Windows ZIP, and Android APK) contains only our open-source runtime, GE renderer, HLE, MIPS interpreter, and on-device dynamic JIT — never code generated from the game.
- **Client-side Bring Your Own ISO (BYO-ISO):** You supply your own legally obtained *Smart Bomb* (`ULUS-10016`) ISO. On the web, it is read locally in your browser and is **never uploaded** to any server.
- **Automated CI enforcement:** Every test run and release package is checked by [`tools/publish_check.py`](tools/publish_check.py) against game filenames, extensions, binary magics, and generated recompiler markers.

---

## How to Play

### Play in Your Browser

Open **<https://vfansss.github.io/bomb2k5/>**:

1. Open the page in a modern browser with **WebAssembly** and **WebGL 2** support (Chromium-based browsers such as Chrome or Edge are recommended for full multi-threaded speed).
2. Drop or select your legally obtained *Smart Bomb* (`ULUS-10016`) `.iso` file.
3. Play immediately — your ISO and saves stay on your device. Tick the box to keep the ISO in the browser too (114 MB) and start at once next time.

### Windows & Android

- **Windows (`SDL3` + `OpenGL 3.3`):** download `bomb2k5-<version>-windows-x64.zip` from [Releases](https://github.com/VFansss/bomb2k5/releases), start `bomb2k5.exe`, and drop your ISO on the window (or pass its path on the command line).
- **Android (`SDL3` + `GLES 3`):** download and install `bomb2k5-<version>-android-arm64.apk` from [Releases](https://github.com/VFansss/bomb2k5/releases), then select your ISO inside the app. Includes full direct touch gameplay, auto-hiding virtual buttons, and gamepad support.
- **macOS & Linux:** build natively from source with the same Python + CMake + Ninja workflow (no WSL2 or Bash scripts required).

### Controls

Play the entire game with **touch or mouse** (direct screen interaction + automatic on-screen controls where needed), a **gamepad**, or the **keyboard**:

| PSP | Keyboard | Touch / Mouse |
| :--- | :--- | :--- |
| Directional buttons | Arrows | Direct tap / drag on menus, bomb, and puzzles (or virtual D-pad) |
| Cross, Circle, Square, Triangle | Z, X, A, S | Direct tap / hold / drag on puzzles (or virtual face buttons) |
| L, R | Q, W | On-screen buttons |
| Start, Select | Enter, Backspace | `START - HOLD MENU` top-right button / on-screen buttons |
| Analog Stick | I, J, K, L | Virtual stick / direct drag on supported puzzles |

### Extra Options & Shareable Bomb Seeds

- **Enhanced OPTIONS menu:** on Windows and Android, the game's own OPTIONS menu adds **frame rate** (`30`, `60`, or `AUTO`), an **FPS counter**, **internal resolution**, **skip intro**, and (on Windows) **full screen**. On desktop, press `F1` to open options at any moment, `F11` to toggle full screen, and `Esc` to leave full screen.
- **Shareable bomb seeds:** to replay the exact same bomb or challenge a friend, run `bomb2k5.exe --seed 1234` or add `?seed=1234` to the web URL. Any number works; without it, every bomb is freshly generated as on the PSP.

---

## Runtime Modes

| Mode | Target | How it works |
| :--- | :--- | :--- |
| **Web Player + WASM JIT** (`build web`) | Browser ([GitHub Pages](https://vfansss.github.io/bomb2k5/)) | Publishes only the WebAssembly runtime (`0 bytes` of game data). Dynamically translates hot guest functions into WebAssembly at runtime (`src/jit/`, toggleable with `?jit=0`) directly from your local ISO. |
| **Windows x64** (`build windows`) | [GitHub Releases](https://github.com/VFansss/bomb2k5/releases) | Runs natively with SDL3 + OpenGL 3.3 (with automatic ANGLE / software fallback) and Media Foundation movie decoding on the fast C++ MIPS interpreter — zero translated game code shipped. |
| **Android ARM64 + ARM64 JIT** (`build android`) | [GitHub Releases](https://github.com/VFansss/bomb2k5/releases) | Runs natively with SDL3 + GLES 3, MediaCodec movie decoding, and our on-device ARM64 dynamic JIT (`src/jit/arm64_compiler.cpp`) for smooth gameplay without shipping any AOT game code. |
| **Headless Runner** (`run headless`) | CI & regression tests | Runs without a window or GPU using the deterministic software GE renderer and simulated clock for repeatable testing. |

---

## Savedata

`bomb2k5` reads and writes the original PSP save file (`PSP/SAVEDATA/ULUS10016/BOMBSAVE.BIN`, `6,932` bytes), so saves are portable across platforms:

| Platform | Save location |
| :--- | :--- |
| **Web** | Browser storage (IndexedDB / persistent virtual `ms0/`). The page asks the browser not to delete it by itself, and shows the answer; clearing the site's data still deletes your saves. Export and import your three profiles as a ZIP file directly from the page |
| **Windows** | Local `ms0/PSP/SAVEDATA/ULUS10016/` in the app data folder |
| **Android** | Private app storage, with profile progress and ZIP backup/restore built into the launcher (and accessible via Android's **Files** app) |

**Memory Card Sync** moves the save between any two of them without files: open it on both (the *E2EE Sync* tab on the page, *Sync with another device* in the Android app, `SAVE SYNC` in the game's OPTIONS menu on Windows), write the code of one on the other, and compare the number shown on both. The save is encrypted from device to device, and the save it replaces is kept beside it.

The complete binary format and checksum details are documented in [`docs/SAVEDATA.md`](docs/SAVEDATA.md).

---

## Building from Source

All builds run natively on **Windows, macOS, and Linux** through stdlib-only Python 3 ([`build.py`](build.py)), CMake 3.24+, and Ninja.

**Prerequisites:** Python 3.11+, Git, CMake 3.24+, Ninja, and a C++20 compiler (GCC / `w64devkit`, Clang, or MSVC). Web builds require [Emscripten (`emsdk`)](https://emscripten.org/) and Node.js; Android builds require JDK 21 and the Android SDK/NDK. (On macOS/Linux, use `python3` in place of `py`.)

```powershell
# Interactive menu listing every build, run, test, and project command
py build.py

# 1. Check for missing tools and how to install them
py build.py install tools

# 2. Build and run the native desktop version
py build.py chain build-run-windows

# 3. Run the legal check and all tests
py build.py chain check-all
```

See [`BUILDING.md`](BUILDING.md) for full instructions covering Windows, Web, Android, Linux, macOS, and headless debugging.

---

## Support the Project

`bomb2k5` is free and open source. If you enjoy it, you can support the developer on [PayPal](https://paypal.me/VFansss).

Donations fund development of `bomb2k5`'s own code only. They are optional, provide no rewards or game content in return, and have no connection with the original publisher or developers of *Smart Bomb*.

---

## Credits, Third-Party Libraries & Licensing

| What | License |
| :--- | :--- |
| Everything not listed below | [AGPL-3.0-only](LICENSE) |
| Dynamic JIT (`src/jit/`): WebAssembly and ARM64 region translator | MIT (see file headers) |
| Submodules and third-party libraries | Their own licenses: see [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md) |

`bomb2k5` builds upon and gratefully acknowledges the following open-source projects (see [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md) and `src/third_party/hell2k/THIRD_PARTY_LICENSES.md` for full details and licenses):

- **[hell2k](https://github.com/VFansss/hell2k)** (AGPL-3.0-only, parts MIT) — Shared PSP runtime (`hell2k_host`), GE renderer, HLE, audio, web portal base, and Memory Card Sync.
- **[PSPRecomp](https://github.com/jessicanataliagta/PSPRecomp)** (MIT, via `hell2k`) — MIPS Allegrex decoder, ELF/PRX loader, and runtime core.
- **[psp-web-recomp](https://github.com/snuri00/psp-web-recomp)** (MIT / LGPL-2.1+, via `hell2k`) — MIPS interpreter, WebGL 2 / GLES 3 GE renderer, PSP HLE host, and `at3_standalone`.
- **[FFmpeg](https://ffmpeg.org) / [PPSSPP](https://github.com/hrydgard/ppsspp)** (`at3_standalone`, LGPL-2.1-or-later, via `hell2k`) — Standalone ATRAC3 / ATRAC3+ audio decoding.
- **[SDL 3](https://github.com/libsdl-org/SDL)** (zlib) — Cross-platform desktop and Android windowing, audio, OpenGL/GLES context, touch, and gamepad support.
- **[Gradle Wrapper](https://github.com/gradle/gradle)** (Apache-2.0) — Android APK build wrapper (build-time only; not shipped in packages).

---

## Documentation

- [`BUILDING.md`](BUILDING.md) — Requirements and every `build.py` command for Windows, Web, Android, Linux, and macOS
- [`docs/TOUCH.md`](docs/TOUCH.md) — Complete direct touch and mouse guide for menus, bomb navigation, and all 16 minigames
- [`docs/COMPATIBILITY.md`](docs/COMPATIBILITY.md) — Compatibility status for modes, puzzles, and platforms
- [`docs/SAVEDATA.md`](docs/SAVEDATA.md) — Binary layout and checksum specification of `ULUS10016/BOMBSAVE.BIN`
- [`docs/LEARNINGS.md`](docs/LEARNINGS.md) — Engineering journal of verified addresses, JIT design, touch projection, and architecture decisions
- [`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md) — Upstream attributions and component licenses
- [`AGENTS.md`](AGENTS.md) — Legal/hygiene rules, toolchain guidelines, and contribution workflow
- [`media/README.md`](media/README.md) — Master logo (`media/logo.svg`), icon regeneration, and screenshot sources
