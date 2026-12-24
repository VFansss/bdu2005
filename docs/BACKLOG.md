# Backlog

Broad next steps and problems found along the way. One line each, with enough context to pick it up later. Delete finished items.

## Next steps

- Find out why PSP-V-JIT is slower than the interpreter here: phones will probably need it.
- Speed up WebAssembly: in the first bomb the processor needs about 20 ms for each 1/60 s on the development PC, against 10 natively.
- Try the page on a phone (touch controls, speed) and in Safari.
- Publish the page with GitHub Pages when the owner wants it.
- Decide whether to ship ANGLE with the Windows package, for computers without OpenGL 3.3 (software drawing covers them for now).
- Ad hoc multiplayer: not now (owner, 2026-12-24). The wireless switch is reported as off.

## Known problems

- Browser: the opening movies fail with "H.264 decode error" and show black, as on Windows, where there is no video decoder yet.
- hell2k answers `sceIoPollAsync` with 0 even when no operation is in progress; `call_system` in `src/game/` corrects it here. It belongs in hell2k, after testing its own game.
- hell2k should treat Sony's plain-ELF libraries as emulated by itself; today `src/game/smart_bomb.cpp` overrides the module calls.
- hell2k writes "WTF: Work Time Fun" as the save title in `savedata.cpp`: it must become a setting before saves are used here.

## Ideas
