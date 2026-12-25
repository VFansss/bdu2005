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

Start skips them. On Windows they need Media Foundation, which the "N" editions lack, and in the browser H.264: without them, and on Linux and macOS, they are skipped. On the owner's phone they were skipped too: probably corrected, to be confirmed. SKIP INTRO in the options skips them always.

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

**Tested by hand** is for a person who played it: change ☐ into ✅, or into ❌ with a word in the notes. **Touch** says which can be played with a finger on the picture: [TOUCH.md](TOUCH.md) explains how. **In Special** is the entry of the menu SINGLE PLAYER, SPECIAL that opens it alone.

All sixteen open on Windows and go on to what comes next. In the browser Wires, Mirrors, Pulleys, Balls, Detonator Rods and Follow Sequence were opened, the others not yet.

| Picture | Minigame | Touch | Tested by hand | In Special | Where | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| ![Wires](../media/minigames/wires.png) | Wires (`Wires`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | WIRES PUZZLE | Story, Challenge, Arcade | |
| ![Mirrors](../media/minigames/mirrors.png) | Mirrors (`Mirror`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | MIRROR PUZZLE | Story, Challenge, Arcade | |
| ![Pulleys, gears and belts](../media/minigames/pulleys.png) | Pulleys, gears and belts (`Pulley`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | PULLEY PUZZLE | Story, Challenge, Arcade | Approved by touch, except the gears with a belt, which could not be selected: corrected, to be tried again |
| ![Balls](../media/minigames/balls.png) | Balls (`Ball`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | BALL PUZZLE | Story, Challenge, Arcade | |
| ![Detonator Rods](../media/minigames/detonator-rods.png) | Detonator Rods (`DetonatorRods`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | No: [how to reach it](#minigames-that-are-not-in-special) | Story, Challenge | One in every bomb of the story |
| ![Robot](../media/minigames/robot.png) | Robot (`Robot`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | ROBOT PUZZLE | Story, Challenge, Arcade | |
| ![Train](../media/minigames/train.png) | Train (`Train`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | TRAIN PUZZLE | Story, Challenge, Arcade | |
| ![Maze Chase](../media/minigames/maze-chase.png) | Maze Chase (`MazeChaseFollow`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>☐ Touch | MAZE CHASE PUZZLE | Story, Challenge, Arcade | Touch works; at some touches the robot kept turning without moving: corrected, to be tried again |
| ![Matching Pairs](../media/minigames/matching-pairs.png) | Matching Pairs (`MatchingPairs`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | No: [how to reach it](#minigames-that-are-not-in-special) | Story, Challenge, Arcade | |
| ![Moving Cups](../media/minigames/moving-cups.png) | Moving Cups (`MovingCups`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | No: [how to reach it](#minigames-that-are-not-in-special) | Story, Challenge, Arcade | |
| ![Deflector](../media/minigames/deflector.png) | Deflector (`Deflections`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | DEFLECTOR PUZZLE | Story, Challenge, Arcade | |
| ![Evasion](../media/minigames/evasion.png) | Evasion (`Connections`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | EVASION PUZZLE | Arcade | |
| ![Detonator Lasers](../media/minigames/detonator-lasers.png) | Detonator Lasers (`Hex`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | DETONATOR LASERS | Arcade | |
| ![Follow Sequence](../media/minigames/follow-sequence.png) | Follow Sequence (`FollowSequence`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | FOLLOW SEQUENCE | Story, Challenge, Arcade | Bonus game in the story |
| ![Audio Pulse](../media/minigames/audio-pulse.png) | Audio Pulse (`Pulse`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | No: [how to reach it](#minigames-that-are-not-in-special) | Story, Challenge, Arcade | Bonus game. It depends on the sound |
| ![Nodes](../media/minigames/nodes.png) | Nodes (`NodeGraph`) | **Yes** | ☐ Windows<br>☐ Web<br>✅ Android<br>✅ Touch | No: [how to reach it](#minigames-that-are-not-in-special) | Story, Challenge, Arcade | Bonus game |

The owner played the eleven of Special on a phone on 2026-12-25, with the buttons, then the other five: no fault in any of them, except for the sound of some challenges (6 and 10), which crackled or was missing: see [BACKLOG.md](BACKLOG.md). Robot began at 25 pictures a second and was at 60 after a pause: see "Frame rate" in [LEARNINGS.md](LEARNINGS.md).

Touch, by a person on a phone: all of them. Changed afterwards, as the owner asked, and tried only with a simulated finger: the fixed stick of Balls and Evasion, the wider sides of Detonator Rods, the turning of Maze Chase, the gears with a belt in Pulleys. Only with a simulated finger too: a long touch on Wires, the volume and the choice of a module.

Also in the program, but not seen in any mode: `Mole`, `Jigsaw` and `Difference`. "Spot The Difference" has a text. Probably left out of the game.

### Minigames that are not in Special

Five minigames have no entry in Special. The quickest way to them, without playing the story:

1. Turn on debug mode: every bomb is open.
2. SINGLE PLAYER, CHALLENGE, then a bomb of this table.
3. DEFUSE (F10 on Windows) finishes the module that is open. Use it until the wanted one comes.

| Minigame | Bombs | Also in Arcade |
| --- | --- | --- |
| Matching Pairs | 4, 7, 9 | Yes, at random |
| Moving Cups | 6, 8, 10 | Yes, at random |
| Audio Pulse | 3, 6, 9, 10 | Yes, at random |
| Nodes | 2, 5, 8, 10 | Yes, at random |
| Detonator Rods | All, always last: it opens when the rest is defused | No |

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
