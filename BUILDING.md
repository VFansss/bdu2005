# Building bomb2k5

Everything goes through `build.py`: run it without arguments for a menu, or as `build.py <category> <command>`. A category alone lists its commands, and `--help` after a command shows its options. Commands below use `py` (Windows); on macOS and Linux use `python3`.

## Requirements

- Python 3.11+, Git, CMake 3.24+, Ninja
- A C++20 compiler: GCC, Clang or MSVC
- On Linux only: the development packages of X11, Wayland, OpenGL and sound that SDL needs. For Ubuntu they are listed in `.github/actions/setup-build/action.yml`
- For WebAssembly only: Emscripten 7.0.1 (`emsdk`, in `PATH`, `EMSDK`, `~/tools/emsdk` or `~/emsdk`) and Node
- For Android only: a JDK 21, and the Android SDK (in `ANDROID_HOME`, `~/tools/android-sdk` or where Android Studio puts it) with platform 37, NDK 29.0.14206865 and CMake 4.1.2

`py build.py install tools` says what is missing and how to install it.

## Commands

`windows` below stands for your system: use `linux` or `macos` there. A build for one system is made on that system.

### Build

Each command leaves its finished result in a folder with its own name, emptied every time:

| Folder | What is in it |
| --- | --- |
| `build/` | Unfinished pieces of the compiler. Deleting it only means compiling everything again |
| `dist/<command>/` | Finished, can be published |
| `private/<command>/` | Finished, **(! Do not redistribute)** |

| Command | Purpose |
| --- | --- |
| `py build.py build windows` | Program in `dist/windows/bomb2k5/`, ready to start, and beside it `bomb2k5-<version>-windows-x64.zip` for players, checked for game data (`.tar.gz` on Linux) |
| `py build.py build windows-debug` | Program for debugging, in `dist/windows-debug/`, without a package |
| `py build.py build web` | The site in `dist/web/`, checked for game data. Needs Emscripten. Players choose their own ISO in the page |
| `py build.py build android` | The APK in `dist/android/`, checked for game data. `--abis arm64-v8a` (phones, the default), `x86_64` (emulator) or both with a comma. Signed when the key is there, see below; otherwise its name says `unsigned` |
| `py build.py build android-debug` | The same with Android's debug key: it can be installed at once, beside the other |

To sign the Android release, put `signing.properties` in `~/.bomb2k5-signing/`, outside the repository, with `bomb2k5.android.keystore.path`, `.keystore.password`, `.key.alias` and `.key.password`. The same names in capitals with `_` work as environment variables.

### Run

| Command | Purpose |
| --- | --- |
| `py build.py run windows` | Start the build that is there; it compiles nothing |
| `py build.py run headless [-- <options>]` | Boot your own copy without a window, compiling first. Needs the ISO anywhere in `.references/`; extracts it into `work/disc/`, saves in `work/ms0/`, pictures in `work/frames/`. Options: `--frames n`, `--seconds n`, `--dump-every n`, `--press frame:hex:length`, `--fps 60`, `--seed n`, `--simulated-clock 1`, `--debug 1`, `--jit 0` or `1` (translate the game while it runs: on in WebAssembly and on ARM64, not available elsewhere), `--count-helpers 1` (what the translator leaves to the interpreter) |
| `py build.py run headless-web [-- <options>]` | The same in WebAssembly, in Node: it measures the web build without a browser. Needs Emscripten and Node |
| `py build.py run web [--dir <folder>]` | Serve the web build on `http://localhost` (`--port`, `--lan` for other devices). Options in the address: `?threads=0`, `?video=software`, `?rate=60`, `?scale=1`, `?debug`, `?seed=1234` (every bomb the same), `?counter`, `?jit=0` (interpreter only), `?test` (measures in the console) |
| `py build.py run dev` | The same through [Vite](https://vite.dev), which reloads the page while you edit `web/` and `config/`. Build the site first: the program itself comes from `dist/web/`. Needs Node.js 20 or later |
| `py build.py run dev-lan` | `run dev` over HTTPS for phones and other computers, on the network or on Tailscale: the addresses are printed at the start. The certificate is made here, so accept the browser's warning once |

### Install

| Command | Purpose |
| --- | --- |
| `py build.py install tools` | Missing tools and the command that installs each one |

### Check

| Command | Purpose |
| --- | --- |
| `py build.py check legal [paths]` | Look for game data in the repository, or in the given folders and archives |
| `py build.py check python` | Python tests |
| `py build.py check cpp` | Compile and run the C++ tests. The one of the translator to ARM64 runs on ARM64 computers and is skipped on others, unless `BOMB2K5_UNICORN` holds the path of the library of the [Unicorn](https://www.unicorn-engine.org) emulator |
| `py build.py check web` | Compare the translator to WebAssembly with the interpreter on thousands of random programs. Needs Emscripten and Node |

### Project

| Command | Purpose |
| --- | --- |
| `py build.py project info` | Versions and detected tools |
| `py build.py project icons` | Regenerate `packaging/windows/bomb2k5.ico` and the Android vector drawables from `media/logo.svg` |
| `py build.py project bump-patch` | Next `VERSION` for a fix |
| `py build.py project bump-minor` | Next `VERSION` for a feature |

### Chain

These run the commands above in order and stop at the first failure.

| Command | Steps |
| --- | --- |
| `py build.py chain build-run-windows` | `build windows`, `run windows` |
| `py build.py chain build-run-web` | `build web`, `run web` |
| `py build.py chain check-all` | Every `check` command |
| `py build.py chain for-testing` | The builds under `testing` in `config/build-for.json` |
| `py build.py chain for-release` | `chain check-all`, then the builds under `release` |

`config/build-for.json` lists which builds go together. To test something else on your computer only, write your own `testing` list in `config/build-for.local.json`, which git ignores.

### Internal

Commands of the categories above that people do not need. The menu lists them last, without a number.

| Command | Who uses it |
| --- | --- |
| `py build.py project save-patch <name>` | Developers: what was edited inside `src/third_party/hell2k` becomes the next file in `patches/` |
| `py build.py project check-version <tag>` | Release workflow: the tag must match `VERSION` |
| `py build.py project release-notes <tag>` | Release workflow: changes that reached `master` without a pull request |

No game data is needed to build or test. Only `run headless` needs your own copy of the game.

## The web page

`build web` puts the page together from `web/`, hell2k's `portal.css` and `memory_card.js`, and `config/web-portal.json`:

| Setting | Meaning |
| --- | --- |
| `projectName`, `gameTitle`, `discId`, `isoLabel`, `repository` | Texts and links |
| `donationUrl` | Empty: no donation link |
| `theme` | A file in `web/themes/`. The present one is described in `DESIGN.md` |
| `relayUrl` | The address of this game on relay-save-now, the service that joins two devices for Memory Card Sync. Empty: the feature is hidden |
| `nativeDownloads`, `firefoxNotice`, `mobileNotice` | Show that part or not |

The Windows program is built with the same `relayUrl`: after a change, build all three. To try another service, such as relay-save-now running on this computer, add `?relay=http://127.0.0.1:8787/v1/games/bomb2k5` to the address of the page, or start the program with `--relay` and that address. The service is a project of its own: there is no server here.

The Android app reads the same names, links and `relayUrl`; its theme is `Look.java`, to be changed together with the one of the page. To see a notice without its browser, add `?notice=firefox`, `firefox-mobile` or `mobile` to the address.

## Publishing

| Workflow | When | What it does |
| --- | --- | --- |
| `ci.yml` | Every push | Checks, then Windows, Android and the page. Linux and macOS are off for now |
| `deploy-web.yml` | CI passed on `master` | Publishes on GitHub Pages the same page that CI built. In the repository's settings, the source of Pages must be "GitHub Actions" |
| `release.yml` | A tag `v` + `VERSION` on `master` | Publishes the Windows package and the signed APK, with checksums. Started by hand it only builds them |

The release needs four secrets in the repository. Without them a tag stops, because an APK with another key could not update the installed ones:

| Secret | Value |
| --- | --- |
| `BOMB2K5_ANDROID_KEYSTORE_BASE64` | The key file, as base64 |
| `BOMB2K5_ANDROID_KEYSTORE_PASSWORD`, `BOMB2K5_ANDROID_KEY_ALIAS`, `BOMB2K5_ANDROID_KEY_PASSWORD` | As in `signing.properties` |

## The PSP runtime

`src/third_party/hell2k` is a submodule, and has PSPRecomp as a submodule of its own. `build.py` checks both out, applies our `patches/` to hell2k and hell2k's own to PSPRecomp before compiling, so a plain `git clone` is enough. When the pinned commit or a patch changes, the next build prepares them again; edits made by hand inside the submodule are kept in a Git stash there.

## Looking at a headless run

`--remote <file>` drives a running game, here or in the window: it obeys commands appended to that text file (press, wait, take a picture, read and write memory), listed in `src/game/remote.hpp`. `touch X Y FRAMES` taps the picture and `drag X Y TO_X TO_Y FRAMES STILL` moves a finger over it, in pixels of 480x272: in the window they become SDL's touch events, so they test what a phone's screen does. `skip-module` defuses the module on screen, like F10 in debug mode. `where` says which puzzle, menu, scene or bomb is on the screen. If the game crashes, its memory is saved beside the file.

For runs that can be repeated, add `--simulated-clock` in the window (`--simulated-clock 1` in the headless runner) and optionally `--seed n`. Time then depends only on the work the game does, so the same commands give the same memory and the same pictures at every run, on any load of the computer. Without `--seed` it uses seed 1. With commands or `--frames` nobody is there to type, so a new profile is called "Player" at once; `--ask-name` shows the keyboard of the window all the same. `draw 0` skips the drawing to reach a scene sooner, `draw 1` turns it back on.

`py tools/contact_sheet.py work/frames work/sheet.png` joins the pictures into one PNG. `PSPWEB_TRACE_HLE=1` in the environment prints every system call.
