# Backlog

Broad next steps and problems found along the way. One line each, with enough context to pick it up later. Delete finished items.

## Next steps

- Android: confirm on the phone that the black screen before a puzzle is gone, and listen to sound and movies.
- Buttons on the screen: the owner will say, game by game, what `config/controls.json` must show.
- Android: draw on a thread of its own, as Windows does, if phones need it.
- Memory Card Sync: the owner publishes the relay (`server/README.md`) and puts its address in `config/web-portal.json`.
- Android: see the new launcher on a phone, with the saves in the Files app.
- Propose `patches/0011` and `patches/0012` to hell2k: another game can then use its Memory Card without copies.
- Android in CI and in the releases, when the owner has a signing key. Decide on the application id `org.bdu2k5.app` before the first public APK: it cannot change later.
- `src/jit/` is MIT and knows nothing of this game: propose it to hell2k in place of PSP-V-JIT, with `patches/0003`.
- Try the page on a phone (touch controls, speed), in Safari, and on a PC with a graphics card: 60 FPS should hold there.
- Publish the page with GitHub Pages when the owner wants it.
- Decide whether to ship ANGLE with the Windows package, for computers without OpenGL 3.3 (software drawing covers them for now).
- Ad hoc multiplayer: not now (owner, 2026-12-24). The wireless switch is reported as off.
- Play the puzzles for real, above all the ones marked "Opens" in `COMPATIBILITY.md`, and listen to Audio Pulse. The browser has seen only Bombs 1 and 2.
- Finish Bombs 8 and 9 of the story: the automatic player stopped with modules left, twice at 9,300 points in Bomb 9. Check that nothing is blocked.
- Try a save copied from a real PSP: it may be encrypted.

## Known problems

- Web: while one long frame loads a level, new code waits in the interpreter, because the browser hands over compiled modules only between frames. ARM64 translates during the frame too.
- The web build shows a warning of hell2k's own `kernel.cpp` (`is_steady` unused) when that file is compiled again.
- Movies are skipped on Linux and macOS, and in browsers without H.264: `src/app/system_movie_decoder.cpp` knows only Windows. Android has MediaCodec, macOS VideoToolbox.
- Smaller versions of a texture (mipmaps) are ignored: only the first is used, so distant surfaces may shimmer. The game gives two or three levels to some of them.
- hell2k answers `sceIoPollAsync` with 0 even when no operation is in progress; `call_system` in `src/game/` corrects it here. It belongs in hell2k, after testing its own game.
- hell2k should treat Sony's plain-ELF libraries as emulated by itself; today `src/game/smart_bomb.cpp` overrides the module calls.
- hell2k has "WTF: Work Time Fun" as the default save title in `savedata.cpp`. Saves here are not affected, because the game gives its own title; it should still become a setting.
- A new profile is always called "Player": `install_player_name` in `src/game/` closes the system keyboard by itself. The windows and the page should let the player type a name.
- `sceUmdRegisterUMDCallBack` is not answered. No effect seen: the disc is never taken out.
- The library in the game has a second, simpler random generator (`0x0893C7B4`, used by a middleware at `0x08933C44` to `0x08934364`). `--seed` does not touch it: no effect on puzzles seen.
- F10 (cheats) pressed outside a module is remembered and defuses the next one entered.
- About five short sound gaps in 100 seconds, at scene changes and when a movie starts: one frame takes 100-185 ms there, and the sound reserve is 60 ms.
- Software drawing in browsers without WebGL 2 uses one processor: `RasterThreads` gives no threads to Emscripten.
