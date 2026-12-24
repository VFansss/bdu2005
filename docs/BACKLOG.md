# Backlog

Broad next steps and problems found along the way. One line each, with enough context to pick it up later. Delete finished items.

## Next steps

- Reach a real level (a bomb) in the headless runner and measure it, native and in WebAssembly.
- Find out why PSP-V-JIT is slower than the interpreter here: phones will probably need it.
- Window, sound and input on Windows (SDL3), then the web portal.
- Ship hell2k's license notices in the package once the main program links the runtime.
- Ad hoc multiplayer: not now (owner, 2026-12-24). The wireless switch is reported as off.

## Known problems

- hell2k answers `sceIoPollAsync` with 0 even when no operation is in progress; `call_system` in `src/game/` corrects it here. It belongs in hell2k, after testing its own game.
- hell2k should treat Sony's plain-ELF libraries as emulated by itself; today `src/game/smart_bomb.cpp` overrides the module calls.
- hell2k writes "WTF: Work Time Fun" as the save title in `savedata.cpp`: it must become a setting before saves are used here.

## Ideas
