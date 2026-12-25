# Backlog

Broad next steps and problems found along the way. One line each, with enough context to pick it up later. Delete finished items.

## Next steps

- The story from Bomb 1 to Bomb 10 played by the owner, after the release (owner, 2026-12-25).
- Android: confirm on the phone that the black screen before a bomb is short now (it was the loading of sounds).
- Debug mode only: the seed is drawn over a black picture between LOADING and PRESS START. The owner leaves it so, and suspects that it is drawn while the game draws too.
- Android: confirm on the phone that Robot opened from Special is soon at 60.
- Follow Sequence: the program knows eight buttons, but only four were seen on the board. The other four are taken from its code: Up, Right, Down, Left.
- About a second of black is left before a bomb of the story: some 4 vblanks between one bank of sounds and the next, in the code that calls `0x08874DBC`.
- Buttons on the screen: the owner will say, game by game, what `config/controls.json` must show.
- Android: draw on a thread of its own, as Windows does, if phones need it.
- Android: see the new launcher on a phone, with the saves in the Files app.
- Linux and macOS later, not in 1.0.0 (owner, 2026-12-25), and out of CI since 2026-12-26. To resume: put their jobs back in `ci.yml` and in `testing` of `config/build-for.json`; the Linux build stopped on a name clash fixed since, but not built again there. Memory Card Sync there: hell2k's client uses the network and the encryption of Windows.
- Propose `patches/0011`, `patches/0012` and `patches/0016` to hell2k: another game can then use its Memory Card without copies.
- `src/jit/` is MIT and knows nothing of this game: propose it to hell2k in place of PSP-V-JIT, with `patches/0003`.
- Try the page on a phone (touch controls, speed), in Safari, and on a PC with a graphics card: 60 FPS should hold there.
- Before the first release (owner): the signing secrets in the repository, and GitHub Pages with "GitHub Actions" as its source. `org.bomb2k5.app` becomes final with the first public APK.
- Decide whether to ship ANGLE with the Windows package, for computers without OpenGL 3.3 (software drawing covers them for now).
- Ad hoc multiplayer: not now (owner, 2026-12-24). The wireless switch is reported as off.
- Play the puzzles for real, above all the ones not yet tested by hand in `COMPATIBILITY.md`. The browser has seen only Bombs 1 and 2.
- Try a save copied from a real PSP: it may be encrypted.

## Known problems

- Web (owner, 2026-12-26): sometimes the sound disappears when a level loads, and Pulleys crashed once while it opened. Not reproduced and the cause is not known. Tried: Pulleys opened again and again in Edge without a graphics card and in Node, with slow and unordered reads of the disc, a slower processor, and touches at random during the loading. The page now says why it stops, wakes a suspended sound, and its diagnostics tell a game that makes no sound from a browser that does not play it: ask for them.
- Android: in Challenge 6 (laser mirrors) the sound crackled, and in Challenge 10 some puzzles had none, or crackled and were mute back at the bomb. The crackle is probably the mix of music and effects passing 16 bits, now limited (`patches/0014`): to be confirmed by ear, after the release (owner, 2026-12-25). The silence was not reproduced on Windows, also with the processor slowed down. If it comes back, note whether `×2` is shown after the JIT number.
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
