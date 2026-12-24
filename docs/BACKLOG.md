# Backlog

Broad next steps and problems found along the way. One line each, with enough context to pick it up later. Delete finished items.

## Next steps

- Reach a real level (a bomb) in the headless runner and measure it, native and in WebAssembly.
- Find out why PSP-V-JIT is slower than the interpreter here: phones will probably need it.
- Web portal.
- Decide whether to ship ANGLE with the Windows package, for computers without OpenGL 3.3 (software drawing covers them for now).
- Ad hoc multiplayer: not now (owner, 2026-12-24). The wireless switch is reported as off.

## Known problems

- hell2k answers `sceIoPollAsync` with 0 even when no operation is in progress; `call_system` in `src/game/` corrects it here. It belongs in hell2k, after testing its own game.
- hell2k should treat Sony's plain-ELF libraries as emulated by itself; today `src/game/smart_bomb.cpp` overrides the module calls.
- hell2k writes "WTF: Work Time Fun" as the save title in `savedata.cpp`: it must become a setting before saves are used here.

## Ideas
