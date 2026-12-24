# AGENTS.md: bdu2005

Rules for contributors and coding agents.

**Mission:** run the PSP game *Smart Bomb* (USA, `ULUS-10016`) natively on Windows, Web, Android, Linux and macOS, by interpreting the player's own copy on the PSP runtime of hell2k.

## 1. Legal and hygiene (non-negotiable)
- Never commit or publish game files, extracted assets, decryption keys, code generated from the game, or binaries linked with that code. They stay in the gitignored `work/`, `build/`, `private/` and `.references/`; `dist/` holds only what can be published.
- `build.py build <command>` leaves its finished result in `dist/<command>/`, or in `private/<command>/` when it contains the game. Never publish, upload or share `private/`, and do not compile private builds unless the owner asks.
- Keep `config/publish_check.json` current: when you identify a new game file format or name, add it.
- Run `build.py check legal <path>` on every folder or archive before it is uploaded anywhere.
- Preserve copyright and license headers in adapted files, and record each source in `THIRD_PARTY_LICENSES.md`.

## 2. Toolchain
- `build.py` (Python 3, stdlib only) + CMake presets + Ninja. Everything works natively on Windows, macOS and Linux: no WSL2, no required shell scripts.
- Commands are `build.py <category> <command>`, with categories `build`, `run`, `install`, `check`, `project` and `chain`. Workflows use them too: change both together.
- Run it with `py build.py` on Windows and `python3 build.py` on macOS and Linux.
- `BUILDING.md` explains how to build everything and is linked from `README.md`. Update it in the same commit that changes a command, requirement or target.
- `src/core/` is standard C++20 with no SDL or OS headers. Platform code lives outside it.
- Paths and tool versions of one person's computer do not belong here. Keep them in a gitignored file or in the agent's own memory.

## 3. Knowledge base
- Read `docs/LEARNINGS.md` before investigating a problem. Add significant challenges and decisions in the commit that settles them, written so that other projects can use them.
- Keep `DIARY.md` current during long work, about every 15 minutes: progress, stumbles and how it went, in plain words.
- Add every feature the owner asks for to `docs/FEATURES.md`: the feature as title, then its criteria, its details and how it is made. Update the entry when any of them changes.
- Put next steps and problems you notice but do not fix in `docs/BACKLOG.md`. Delete finished items.
- When known, document the save format in `docs/SAVEDATA.md` and the status of each part of the game in `docs/COMPATIBILITY.md`.
- Documents live in `docs/` or in the root.

## 4. References
- `.references/` is gitignored and strictly read-only: cloned repositories, the game copy, anything useful that must not be committed. Start from `.references/NOTES.md`.
- Adapt patterns to this project; check the license before reusing code.

## 5. Tests and commits
- Write tests alongside each module. They pass without game data; tests that need it skip with a message.
- Run `build.py chain check-all` before every commit, and read the list of staged files: no game data, temporary files or local paths.
- Commit on the topic branch at each working milestone. Open the pull request when the owner asks.
- Develop on topic branches (`feature/`, `fix/`, `docs/`) and merge to `master` through pull requests. Release tags (`vX.Y.Z`) go on `master`.
- Do not add other long-lived branches (`dev`, `release/*`) unless the owner explicitly asks. Record the reason in `docs/LEARNINGS.md`.
- Focused Conventional Commits.
- Keep builds free of warnings.
- If a requirement or the game's behaviour is unclear and cannot be verified, ask the owner instead of guessing.
- All repository content is in English.

## 6. Versioning
- The root `VERSION` file is the only source. Nothing else hardcodes a version.
- Feature branch merged: bump minor, reset patch. Fix: bump patch. Major: only the owner.
- Release tags are `v` + `VERSION`.

## 7. Actions that need the owner's explicit request
Agents often run with the owner's GitHub account, so GitHub will not stop them. Never do these on your own initiative:
- push directly to `master`, or merge with failing CI;
- create, move or delete a `v*` tag, or delete a release;
- change or disable a repository protection.

## Recompilation rules
- Public builds contain the interpreter or JIT, never code generated from the game. Generated code stays in the gitignored `work/`, and local AOT builds are never uploaded.
- The recompiler is pinned to a commit. Change it only through ordered files in `patches/`, applied by the builds that need them.
- Code the AOT or JIT cannot handle falls back to the interpreter. Test JIT results against the interpreter.
- Game-specific patches live in the game's profile and check known bytes at known addresses before changing anything.
- Files meant for an upstream project carry their own MIT header, are written without consulting GPL sources, and never receive code from the AGPL part.

## Architecture
- The PSP runtime is the `src/third_party/hell2k` submodule, linked as the library `hell2k_host`. Do not copy its files here. A change it needs is an ordered file in `patches/`: edit inside the submodule, then `build.py project save-patch <name>`. Propose patches useful to both games to hell2k, and drop them here when the pinned commit moves.
- What only Smart Bomb needs is in `src/game/`, installed over the shared host at start.
