# Features

What the owner asked for: under each feature, what it must do and how it is made. Status: **done**, **in progress** or **planned**.

## Options menu
**Status: done.** Not tried on a computer with a graphics card: there the resolution can change, here only x1 is possible.

Criteria:
- On Windows the options are inside the game, in its own OPTIONS menu, drawn like the existing AUDIO and HIGH SCORES entries.
- They are in the list itself, not on another page. Cross moves an entry to its next value: `RESOLUTION 1X` becomes `RESOLUTION 2X`, and so on in a circle. On and off work the same way.
- The web page has its own options, under the picture.
- Choices are remembered.

| Option | Values | Where |
| --- | --- | --- |
| Frame rate | Automatic, 30 FPS (as on PSP), 60 FPS | Windows, web |
| FPS counter | On, off | Windows, web |
| Resolution | Automatic, x1, x2, x3, x4, **always with the resulting size**: 480 x 272, 960 x 544, 1440 x 816, 1920 x 1088 | Windows, web |
| Full screen | On, off | Windows, web |
| JIT | On, off | Web only |
| Debug mode | See below | Web: checkbox. Windows: Konami code |

How it is made:
- Game menu: when OPTIONS opens, `src/game/options_menu.cpp` adds copies of the HIGH SCORES entry to the game's list, with our texts. The game draws them, moves the selection and fades them; only Cross, left and right on our entries are kept from it. The size of the resolution is a second line that cannot be selected.
- The list starts a little higher and further left than in the original, to make room.
- F1 opens the same options over the paused game, also inside a bomb (`src/app/overlay.cpp`). F11 or Alt+Enter switch full screen. Choices are kept in `settings.txt` beside the saves (`src/app/settings.cpp`).
- Web: `web/index.html` and `web/app.js`. Options change while the game runs.
- Automatic frame rate uses 60, and goes back to a steady 30 when 60 comes out uneven (`src/game/frame_rate.cpp`).
- Without a 3D card the resolution stays 480 x 272, and the menu says so.
- Windows has no JIT option because it has no JIT: it runs the interpreter.

## Debug mode
**Status: done** on Windows and web.

Criteria:
- Web: a checkbox. Windows: the Konami code in the main menu (up, up, down, down, left, right, left, right, Circle, Cross), confirmed by a sound.
- Its saves are separate from the normal ones, exactly as in hell2k.

How it is made:
- The code counts only while the menu music plays, which is how the program knows that the player is in the menus (`src/game/debug_mode.cpp`). The game does not receive the last Cross.
- Saves go to `ms0_debug`, beside `ms0`, from the moment debug mode starts. It stays on until the game is closed or the page is reloaded.
- It unlocks a command that defuses the current module: F10 on Windows, a button on the web.
