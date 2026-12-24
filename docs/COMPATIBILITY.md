# Compatibility

What works of *Smart Bomb* (USA, `ULUS-10016`), and how we know. Update the row when you play something.

| Status | Meaning |
| --- | --- |
| **Played** | Somebody solved it with the buttons, and it behaved well |
| **Opens** | It loads, looks right and goes on to what comes next, but it was completed with the debug command, not solved |
| **Partly** | Only a part was seen: the note says which |
| **Untested** | Never seen |
| **Missing** | Known not to work |

Unless a note says otherwise, the checks are of 2026-12-24, on Windows without a graphics card, in the runner without a window: same runtime and same drawing as the window, but nobody listened to the sound. In the browser only what the Web column says was tried. Android has run only in an emulator, too slow to play: see [Android](#android). Linux and macOS have no build to try yet.

## Modes

| Mode | Windows | Web | Notes |
| --- | --- | --- | --- |
| Start, title, menus | Played | Played | |
| Profiles, save and load | Played | Played | Three profiles. A new one takes the name you type, up to 9 characters; the game shows small and capital letters, digits and signs. On Android the window for the name was not tried on a phone yet. Format in [SAVEDATA.md](SAVEDATA.md) |
| Options, high scores | Played | Partly | Web: the game's own options were not checked one by one |
| Story | Opens | Partly | 10 bombs, listed below |
| Arcade: Easy, Medium, Hard, Extreme | Opens | Untested | All four from the first puzzle to "Mission Complete": 10 puzzles in Easy, 20 in Medium, 15 in Hard and Extreme (one run each). The last is always Detonator Lasers |
| Challenge, 1 to 10 | Opens | Untested | The bombs of the story against the clock, which counts up. All ten load; none was taken to the end |
| Special, 11 puzzles | Opens | Untested | All eleven load. Evasion, Follow Sequence, Deflector and Detonator Lasers end after one puzzle and reach "Mission Complete"; for the others the first three puzzles were seen |
| Explosion, game over, try again | Played | Played | |
| Multiplayer, downloaded bombs | Missing | Missing | No wireless: the entry cannot be selected |
| Languages other than English | Untested | Untested | The disc has their texts |

### Story

| Bomb | Place | Windows | Web | Puzzles in it |
| --- | --- | --- | --- | --- |
| 1 | BDU Headquarters | Opens | Opens | Mirrors x2, Balls, Wires, Detonator Rods, Follow Sequence, Pulleys |
| 2 | Radio Telescope | Opens | Partly | Balls, Nodes, Wires, Train, Detonator Rods, Pulleys, Deflector |
| 3 | Radio Telescope | Opens | Untested | Mirrors, Balls, Robot x2, Wires, Train, Detonator Rods, Audio Pulse |
| 4 | Defence Technology Office | Opens | Untested | Mirrors, Balls, Train, Detonator Rods, Follow Sequence, Pulleys, Matching Pairs x2, Deflector |
| 5 | Defence Technology Office | Opens | Untested | Mirrors, Balls, Nodes, Robot, Wires, Detonator Rods, Pulleys, Maze Chase x2 |
| 6 | The Radar Base | Opens | Untested | Balls, Robot, Wires, Train, Detonator Rods, Deflector, Moving Cups, Audio Pulse, Maze Chase |
| 7 | The Radar Base | Opens | Untested | Mirrors, Balls, Wires, Train, Detonator Rods, Follow Sequence, Pulleys, Matching Pairs, Deflector, Maze Chase |
| 8 | Ocean Platform | Opens | Untested | Mirrors, Balls, Nodes, Robot, Train, Detonator Rods, Pulleys, Deflector, Moving Cups, Maze Chase |
| 9 | Ocean Platform | Opens | Untested | Mirrors, Balls, Robot, Wires, Train, Detonator Rods, Follow Sequence, Matching Pairs, Audio Pulse, Maze Chase |
| 10 | BDU Headquarters | Opens | Untested | Mirrors, Balls, Nodes, Robot, Wires, Detonator Rods, Pulleys, Deflector, Moving Cups, Audio Pulse |

All ten were taken to the end. In Bombs 8 and 9 many modules say LOCKED until a neighbour is defused, and the detonator until everything else is: that is the game, not a fault. The puzzles are those found in memory with the bomb loaded; Challenge has the same ones in the bomb with the same number, compared for all ten.

## Movies

Two kinds: files, and scenes that the game draws in 3D while they play.

| File | Length | Windows | Web | Notes |
| --- | --- | --- | --- | --- |
| `EIDOS.PMF` | 10 s | Played | Played | At start |
| `CORE1.PMF`, `CORE2.PMF` | 8 s, 7 s | Played | Played | At start, only one of the two |
| `ICON1.PMF` | 2 s | - | - | Icon of the PSP menu: the game never plays it |

Start skips them. On Windows they need Media Foundation, which the "N" editions lack, and in the browser H.264: without them, and on Linux and macOS, they are skipped.

| 3D scene | Windows | Web | Notes |
| --- | --- | --- | --- |
| Introduction, before Bomb 1 | Opens | Played | |
| Before Bombs 2, 4, 6, 8 and 10 | Opens | Partly | Seen with their subtitles, up to the briefing. Web: Bomb 2 |
| After Bombs 3, 5 and 7, then "Mission Complete" | Opens | Untested | After Bombs 1, 2, 4, 6 and 8 the game goes straight to the next bomb |
| After Bomb 9, then "Mission Complete" | Opens | Untested | |
| Ending, after Bomb 10 | Opens | Untested | Seen for about a minute, not to its last frame |
| Failure in Bombs 2, 4, 6, 8 and 10 | Opens | Untested | Bomb 1 has its own, seen before. The game's list has one failure for 2 and 3, 4 and 5, 6 and 7, 8 and 9 |
| Credits | Untested | Untested | |

## Minigames

The names are those of the game's menus and texts. In brackets the name in the program, `BS...GameObject`.

**Tested by hand** is for a person who played it: change ☐ into ✅, or into ❌ with a word in the notes. **Touch** says which can be played with a finger on the picture.

| Picture | Minigame | Touch | Tested by hand | Windows | Web | Where | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- |
| <img src="../media/minigames/wires.png" width="240" alt="Wires"> | Wires (`Wires`) | **Yes**: tap a tile to turn it | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | Played | Opens | Story, Arcade, Special |  |
| <img src="../media/minigames/mirrors.png" width="240" alt="Mirrors"> | Mirrors (`Mirror`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Opens | Story, Arcade, Special |  |
| <img src="../media/minigames/pulleys.png" width="240" alt="Pulleys, gears and belts"> | Pulleys, gears and belts (`Pulley`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Opens | Story, Arcade, Special |  |
| <img src="../media/minigames/balls.png" width="240" alt="Balls"> | Balls (`Ball`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Opens | Story, Arcade, Special |  |
| <img src="../media/minigames/detonator-rods.png" width="240" alt="Detonator Rods"> | Detonator Rods (`DetonatorRods`) | **Yes**: drag a rod down, tap beside it to turn | ☐ Windows<br>☐ Web<br>☐ Android<br>☐ Touch | Opens | Opens | Story | One in every bomb of the story |
| <img src="../media/minigames/robot.png" width="240" alt="Robot"> | Robot (`Robot`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Untested | Story, Arcade, Special |  |
| <img src="../media/minigames/train.png" width="240" alt="Train"> | Train (`Train`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Untested | Story, Arcade, Special |  |
| <img src="../media/minigames/maze-chase.png" width="240" alt="Maze Chase"> | Maze Chase (`MazeChaseFollow`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Untested | Story, Arcade, Special |  |
| <img src="../media/minigames/matching-pairs.png" width="240" alt="Matching Pairs"> | Matching Pairs (`MatchingPairs`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Untested | Story, Arcade |  |
| <img src="../media/minigames/moving-cups.png" width="240" alt="Moving Cups"> | Moving Cups (`MovingCups`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Untested | Story, Arcade |  |
| <img src="../media/minigames/deflector.png" width="240" alt="Deflector"> | Deflector (`Deflections`) | **Yes**: drag the mirror | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | Opens | Untested | Story, Arcade, Special |  |
| <img src="../media/minigames/evasion.png" width="240" alt="Evasion"> | Evasion (`Connections`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Untested | Arcade, Special |  |
| <img src="../media/minigames/detonator-lasers.png" width="240" alt="Detonator Lasers"> | Detonator Lasers (`Hex`) | **Yes**: tap a cell, touch the rail to move a detector | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | Opens | Untested | Arcade, Special |  |
| <img src="../media/minigames/follow-sequence.png" width="240" alt="Follow Sequence"> | Follow Sequence (`FollowSequence`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Opens | Story, Arcade, Special | Bonus game in the story |
| <img src="../media/minigames/audio-pulse.png" width="240" alt="Audio Pulse"> | Audio Pulse (`Pulse`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Untested | Story, Arcade | Bonus game. It depends on the sound, which nobody has listened to |
| <img src="../media/minigames/nodes.png" width="240" alt="Nodes"> | Nodes (`NodeGraph`) | No | ☐ Windows<br>☐ Web<br>☐ Android | Opens | Untested | Story, Arcade | Bonus game |

Also in the program, but not seen in any mode: `Mole`, `Jigsaw` and `Difference`. "Spot The Difference" has a text. Probably left out of the game.

Wires, Detonator Lasers and Deflector can also be played by touching the picture. Tried with the mouse (Wires) and with touch events (Wires, Deflector) on Windows, with touch events in the browser (Wires), and without a window for all three, in Special, Arcade and in Bomb 10 of the story. The owner played all three by touch on a phone. Moving the detectors was tried without a window only. Detonator Rods, the menus and the choice of a module were tried without a window only: Bomb 1 to "Mission Complete", with its other modules skipped by debug mode.

## Android

On the owner's phone, 2026-12-24: the game plays at an excellent frame rate with the JIT, menus and the three touch puzzles work. The rows below are from the emulator (Android 10, x86-64), unless they say otherwise.

| Part | Status | Notes |
| --- | --- | --- |
| Install, choose the ISO, refuse a wrong file | Played | |
| Start to the title, buttons on the screen | Opens | |
| Drawing with OpenGL ES 3 | Partly | Right up to the title. Without OpenGL ES 3 the processor draws, also seen |
| HOLD MENU, then play again | Partly | It goes back to the first screen; the second start was not followed to the end |
| Movies | Partly | The device decodes them; nobody has seen them on the screen |
| Menus, puzzles, touch | Played | On the phone, from Special in debug mode |
| Saves, sound, pause | Untested | |

## How to check the rest

- Debug mode opens every mode and bomb from the menu, with saves of its own.
- The debug command defuses the module on screen: F10 on Windows, a button on the page.
- `--seed` repeats a bomb, `--simulated-clock` a whole run.
