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
| Profiles, save and load | Played | Played | Three profiles. A new one is always called "Player", see [BACKLOG.md](BACKLOG.md). Format in [SAVEDATA.md](SAVEDATA.md) |
| Options, high scores | Played | Partly | Web: the game's own options were not checked one by one |
| Story | Opens, but for the end of 8 and 9 | Partly | 10 bombs, listed below |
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
| 8 | Ocean Platform | Opens (part) | Untested | Mirrors, Balls, Nodes, Robot, Train, Detonator Rods, Pulleys, Deflector, Moving Cups, Maze Chase |
| 9 | Ocean Platform | Opens (part) | Untested | Mirrors, Balls, Robot, Wires, Train, Detonator Rods, Follow Sequence, Matching Pairs, Audio Pulse, Maze Chase |
| 10 | BDU Headquarters | Opens | Untested | Mirrors, Balls, Nodes, Robot, Wires, Detonator Rods, Pulleys, Deflector, Moving Cups, Audio Pulse |

"Opens (part)": several modules completed, but the end was not reached. The automatic player moves at random and stopped with modules left; whether something is blocked there is not known. The puzzles are those found in memory with the bomb loaded; Challenge has the same ones in the bomb with the same number, compared for all ten.

## Movies

Two kinds: files, and scenes that the game draws in 3D while they play.

| File | Length | Windows | Web | Notes |
| --- | --- | --- | --- | --- |
| `EIDOS.PMF` | 10 s | Played | Played | At start |
| `CORE1.PMF`, `CORE2.PMF` | 8 s, 7 s | Played | Played | At start, only one of the two |
| `ICON1.PMF` | 2 s | - | - | Icon of the PSP menu: the game never plays it |

On Windows they need Media Foundation, which the "N" editions lack, and in the browser H.264: without them, and on Linux and macOS, they are skipped.

| 3D scene | Windows | Web | Notes |
| --- | --- | --- | --- |
| Introduction, before Bomb 1 | Opens | Played | |
| Before Bombs 2, 4, 6, 8 and 10 | Opens | Partly | Seen with their subtitles, up to the briefing. Web: Bomb 2 |
| After Bombs 3, 5 and 7, then "Mission Complete" | Opens | Untested | After Bombs 1, 2, 4 and 6 the game goes straight to the next bomb |
| After Bomb 9 | Untested | Untested | |
| Ending, after Bomb 10 | Opens | Untested | Seen for about a minute, not to its last frame |
| Failure in Bombs 2, 4, 6, 8 and 10 | Opens | Untested | Bomb 1 has its own, seen before. The game's list has one failure for 2 and 3, 4 and 5, 6 and 7, 8 and 9 |
| Credits | Untested | Untested | |

## Minigames

The names are those of the game's menus and texts. In brackets the name in the program, `BS...GameObject`.

| Minigame | Windows | Web | Where | Notes |
| --- | --- | --- | --- | --- |
| Wires (`Wires`) | Played | Opens | Story, Arcade, Special | |
| Mirrors (`Mirror`) | Opens | Opens | Story, Arcade, Special | |
| Pulleys, gears and belts (`Pulley`) | Opens | Opens | Story, Arcade, Special | |
| Balls (`Ball`) | Opens | Opens | Story, Arcade, Special | |
| Detonator Rods (`DetonatorRods`) | Opens | Opens | Story | One in every bomb of the story |
| Robot (`Robot`) | Opens | Untested | Story, Arcade, Special | |
| Train (`Train`) | Opens | Untested | Story, Arcade, Special | |
| Maze Chase (`MazeChaseFollow`) | Opens | Untested | Story, Arcade, Special | |
| Matching Pairs (`MatchingPairs`) | Opens | Untested | Story, Arcade | |
| Moving Cups (`MovingCups`) | Opens | Untested | Story, Arcade | |
| Deflector (`Deflections`) | Opens | Untested | Story, Arcade, Special | |
| Evasion (`Connections`) | Opens | Untested | Arcade, Special | |
| Detonator Lasers (`Hex`) | Opens | Untested | Arcade, Special | |
| Follow Sequence (`FollowSequence`) | Opens | Opens | Story, Arcade, Special | Bonus game in the story |
| Audio Pulse (`Pulse`) | Opens | Untested | Story, Arcade | Bonus game. It depends on the sound, which nobody has listened to |
| Nodes (`NodeGraph`) | Opens | Untested | Story, Arcade | Bonus game |
| `Mole`, `Jigsaw`, `Difference` | - | - | Not seen in any mode | They are in the program, and "Spot The Difference" has a text. Probably left out of the game |

Wires, Detonator Lasers and Deflector can also be played by touching the picture. Tried with the mouse (Wires) and with touch events (Wires, Deflector) on Windows, with touch events in the browser (Wires), and without a window for all three, in Special, Arcade and in Bomb 10 of the story. No board was solved that way from start to end.

## Android

Emulator with Android 10 on x86-64, 2026-12-24. The ARM64 app compiles, and nobody has started it yet.

| Part | Status | Notes |
| --- | --- | --- |
| Install, choose the ISO, refuse a wrong file | Played | |
| Start to the title, buttons on the screen | Opens | |
| Drawing with OpenGL ES 3 | Partly | Right up to the title. Without OpenGL ES 3 the processor draws, also seen |
| HOLD MENU, then play again | Partly | It goes back to the first screen; the second start was not followed to the end |
| Movies | Partly | The device decodes them; nobody has seen them on the screen |
| Menus, puzzles, touch, saves, sound, pause | Untested | |

## How to check the rest

- A save with everything open: see the values in [SAVEDATA.md](SAVEDATA.md).
- The debug command defuses the module on screen: F10 on Windows, a button on the page.
- `--seed` repeats a bomb, `--simulated-clock` a whole run.
