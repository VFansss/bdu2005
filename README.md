# bomb2k5

Cross-platform recompilation for *Smart Bomb*, the 2005 PSP game.

| Main menu | Options |
| :---: | :---: |
| <a href="media/screenshots/screenshot-1.png"><img src="media/screenshots/screenshot-1.png" width="420" alt="Smart Bomb main menu running in bomb2k5" /></a> | <a href="media/screenshots/screenshot-2.png"><img src="media/screenshots/screenshot-2.png" width="420" alt="The game's OPTIONS menu with frame rate, FPS counter, resolution and full screen added" /></a> |
| Gears | Mirrors |
| <a href="media/screenshots/screenshot-3.png"><img src="media/screenshots/screenshot-3.png" width="420" alt="Gears and belts puzzle running in bomb2k5" /></a> | <a href="media/screenshots/screenshot-4.png"><img src="media/screenshots/screenshot-4.png" width="420" alt="Laser and mirrors puzzle running in bomb2k5" /></a> |
| Circuit | Marbles |
| <a href="media/screenshots/screenshot-5.png"><img src="media/screenshots/screenshot-5.png" width="420" alt="Coloured wires puzzle running in bomb2k5" /></a> | <a href="media/screenshots/screenshot-6.png"><img src="media/screenshots/screenshot-6.png" width="420" alt="Marble maze puzzle running in bomb2k5" /></a> |

<p align="center"><sub>Screenshots of <b>bomb2k5</b> running with a user-supplied copy of <i>Smart Bomb</i> (<code>ULUS-10016</code>). Click any image to view full size.</sub></p>

**Work in progress:** it runs on Windows and in the browser. Every mode except multiplayer opens; most puzzles still wait for somebody to play them for real. [What works](docs/COMPATIBILITY.md) has the details. There is no public release yet.

bomb2k5 contains no game files. It needs your own copy of the game, USA edition (`ULUS-10016`).

## Playing

On Windows start `bomb2k5.exe` and drop your ISO on the window. In the browser choose the ISO on the page. The copy and the saves stay on your computer. The page shows the progress of your three profiles, and keeps a copy of them in a ZIP file when you ask. It also asks the browser not to delete them by itself, and shows the answer; clearing the site's data still deletes them. Tick the box to keep the ISO in the browser too (114 MB) and start at once next time.

| PSP | Keyboard |
| --- | --- |
| Directional buttons | Arrows |
| Cross, Circle, Square, Triangle | Z, X, A, S |
| L, R | Q, W |
| Start, Select | Enter, Backspace |
| Stick | I, J, K, L |

Gamepads work too. Three puzzles can also be played on the picture, with a finger or the mouse: tap a tile of Wires to turn it, tap a cell of Detonator Lasers, drag the mirror of Deflector.

On Windows, the OPTIONS menu of the game also has the frame rate, an FPS counter, the resolution and full screen; F1 opens them at any moment. F11 switches to full screen and Esc leaves.

To play the same bomb again, or give it to a friend, start `bomb2k5.exe --seed 1234` or add `?seed=1234` to the address of the page. Any number works. Without it every bomb is new, as in the original.

## More

- [How to build it](BUILDING.md)
- [What works](docs/COMPATIBILITY.md)
- [Format of the saves](docs/SAVEDATA.md)
- [Third-party licenses](THIRD_PARTY_LICENSES.md)

## License

AGPL-3.0-only, see [LICENSE](LICENSE). Submodules in `src/third_party/` keep their own licenses.

This is an unofficial fan project, not affiliated with or endorsed by the owners of *Smart Bomb*.
