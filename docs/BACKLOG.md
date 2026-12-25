# Backlog

Broad next steps and problems found along the way. One line each, with enough context to pick it up later. Delete finished items.

## Next steps

- Android: confirm on the phone that the black screen before a bomb is short now (it was the loading of sounds), and listen to sound and movies.
- Android: confirm on the phone the gears with a belt in Pulleys, the fixed stick, the turning of Maze Chase, one SKIP for all the movies, and the only profile after a challenge.
- Debug mode only: the seed is drawn over a black picture between LOADING and PRESS START. The owner leaves it so, and suspects that it is drawn while the game draws too.
- Android: confirm on the phone the touch commands of 2026-12-25 (`TOUCH.md`), and that Robot opened from Special is soon at 60.
- Follow Sequence: the program knows eight buttons, but only four were seen on the board. The other four are taken from its code: Up, Right, Down, Left.
- About a second of black is left before a bomb of the story: some 4 vblanks between one bank of sounds and the next, in the code that calls `0x08874DBC`.
- Buttons on the screen: the owner will say, game by game, what `config/controls.json` must show.
- Android: draw on a thread of its own, as Windows does, if phones need it.
- Memory Card Sync: the owner publishes the relay (`server/README.md`) and puts its address in `config/web-portal.json`.
- Android: see the new launcher on a phone, with the saves in the Files app.
- Propose `patches/0011` and `patches/0012` to hell2k: another game can then use its Memory Card without copies.
- Android in CI and in the releases, when the owner has a signing key. Decide on the application id `org.bomb2k5.app` before the first public APK: it cannot change later.
- `src/jit/` is MIT and knows nothing of this game: propose it to hell2k in place of PSP-V-JIT, with `patches/0003`.
- Try the page on a phone (touch controls, speed), in Safari, and on a PC with a graphics card: 60 FPS should hold there.
- Publish the page with GitHub Pages when the owner wants it.
- Decide whether to ship ANGLE with the Windows package, for computers without OpenGL 3.3 (software drawing covers them for now).
- Ad hoc multiplayer: not now (owner, 2026-12-24). The wireless switch is reported as off.
- Play the puzzles for real, above all the ones not yet tested by hand in `COMPATIBILITY.md`. The browser has seen only Bombs 1 and 2.
- Try a save copied from a real PSP: it may be encrypted.

## Known problems

- Android: the opening movies were always skipped on the owner's phone, probably because the decoder gave its colour format a name that the program refused. It now reads the description of the picture instead: to be confirmed on the phone. If they are still skipped, a message says why.
- Android: in Challenge 6 (laser mirrors) the sound crackled, and in Challenge 10 some puzzles had none, or crackled and were mute back at the bomb. The crackle is probably the mix of music and effects passing 16 bits, now limited (`patches/0014`): to be confirmed by ear. The silence was not reproduced on Windows, also with the processor slowed down. If it comes back, note whether `×2` is shown after the JIT number.
- Web: while one long frame loads a level, new code waits in the interpreter, because the browser hands over compiled modules only between frames. ARM64 translates during the frame too.
- The web build shows a warning of hell2k's own `kernel.cpp` (`is_steady` unused) when that file is compiled again.
- Movies are skipped on Linux and macOS, and in browsers without H.264: `src/app/system_movie_decoder.cpp` knows only Windows. Android has MediaCodec, macOS VideoToolbox.
- Smaller versions of a texture (mipmaps) are ignored: only the first is used, so distant surfaces may shimmer. The game gives two or three levels to some of them.
- hell2k answers `sceIoPollAsync` with 0 even when no operation is in progress; `call_system` in `src/game/` corrects it here. It belongs in hell2k, after testing its own game.
- hell2k should treat Sony's plain-ELF libraries as emulated by itself; today `src/game/smart_bomb.cpp` overrides the module calls.
- hell2k has "WTF: Work Time Fun" as the default save title in `savedata.cpp`. Saves here are not affected, because the game gives its own title; it should still become a setting.
- `sceUmdRegisterUMDCallBack` is not answered. No effect seen: the disc is never taken out.
- The library in the game has a second, simpler random generator (`0x0893C7B4`, used by a middleware at `0x08933C44` to `0x08934364`). `--seed` does not touch it: no effect on puzzles seen.
- F10 (cheats) pressed outside a module is remembered and defuses the next one entered.
- Software drawing in browsers without WebGL 2 uses one processor: `RasterThreads` gives no threads to Emscripten.
