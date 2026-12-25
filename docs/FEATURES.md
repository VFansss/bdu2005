# Features

What the owner asked for: under each feature, what it must do and how it is made. Status: **done**, **in progress** or **planned**.

## Platforms
**Status: in progress.** Windows and web work. Android works in the emulator and waits for a real phone.

Criteria:
- Windows first, then the web version in WebAssembly, then Android.
- It should feel native: solid graphics, no crackling sound, a steady 30 FPS or 60.
- Players bring their own copy of the game. No online play for now.

How it is made and what is missing:
- One program on the PSP runtime of hell2k. Windows runs the interpreter; the web page and Android translate the game while it runs, see "JIT".
- Without a graphics card Windows draws with the processor, on every core.
- What was played and what was only opened is in `COMPATIBILITY.md`.
- Still open: tests by us on a computer with a graphics card and on phones. See `docs/BACKLOG.md`.

## Options menu
**Status: done.** Not tried on a computer with a graphics card: there the resolution can change, here only x1 is possible.

Criteria:
- On Windows the options are inside the game, in its own OPTIONS menu, drawn like the existing AUDIO and HIGH SCORES entries.
- They are in the list itself, not on another page. Cross moves an entry to its next value: `RESOLUTION 1X` becomes `RESOLUTION 2X`, and so on in a circle. On and off work the same way.
- The web page has its own options, under the picture.
- Choices are remembered.

| Option | Values | Where |
| --- | --- | --- |
| Frame rate | Automatic, 30 FPS (as on PSP), 60 FPS. At first 60 on Windows and Android, Automatic on the web | Windows, web, Android |
| Skip intro | On, off (as on PSP, at first). From the next start | Windows, web, Android |
| FPS counter | Off at first: who plays wants to play (owner). On Android it also shows the state of the JIT, which works either way | Windows, web, Android |
| Resolution | Automatic, x1, x2, x3, x4, **always with the resulting size**: 480 x 272, 960 x 544, 1440 x 816, 1920 x 1088 | Windows, web |
| Full screen | On, off | Windows, web |
| Save sync | Opens Memory Card Sync, see below | Windows |
| JIT | On, off | Web, Android |
| Debug mode | See below | Web: checkbox. Android: switch on the first screen. Windows: Konami code |

How it is made:
- Game menu: when OPTIONS opens, `src/game/options_menu.cpp` adds copies of the HIGH SCORES entry to the game's list, with our texts. The game draws them, moves the selection and fades them; only Cross, left and right on our entries are kept from it. The size of the resolution is a second line that cannot be selected.
- Skip intro gives the game no movie decoder: it then goes past its movie files, which it plays only at the start, and shows only its loading picture. The scenes between bombs stay. `--skip-intro` does the same for one run on Windows.
- The list starts a little higher and further left than in the original, to make room.
- F1 opens the same options over the paused game, also inside a bomb (`src/app/overlay.cpp`). A click changes a row, and its `<` goes back; the click that closes a menu is not passed to the game. F11 or Alt+Enter switch full screen. Choices are kept in `settings.txt` beside the saves (`src/app/settings.cpp`).
- Web: `web/index.html` and `web/app.js`. Options change while the game runs.
- Automatic frame rate uses 60, and goes back to a steady 30 when 60 comes out uneven (`src/game/frame_rate.cpp`).
- Without a 3D card the resolution stays 480 x 272, and the menu says so.
- Windows has no JIT option because it has no JIT: it runs the interpreter.

## JIT
**Status: done.** The owner finds the speed on a phone excellent (2026-12-24).

Criteria:
- Web and Android translate the game while it runs, to reach 60 FPS where the device can. The owner judges the frame rate.
- Not on Windows: excessive, the interpreter is enough there.
- It can be turned off.

How it is made:
- `src/jit/region_translator.cpp` makes WebAssembly functions out of the game's code. On ARM64 `src/jit/arm64_compiler.cpp` turns the same functions into machine code, so both follow the same rules and the same tests.
- Checked on ARM64 without an ARM computer, in the Unicorn emulator: thousands of random programs, and the real game up to the first bomb with the same pictures as the interpreter. Speed not measured.

## Android app
**Status: in progress.** The owner plays it on a phone; `COMPATIBILITY.md` says what was tried.

Criteria:
- Players choose their own ISO; another file or another disc is refused with a clear message.
- The PSP's buttons are on the screen: see "Buttons on the screen".
- Choosing a puzzle does not leave the screen black for seconds.
- Saves stay on the device and are in Android's backup; the disc is not.

How it is made:
- `android/`, with SDL, and the reader of disc images taken from hell2k while building. `LauncherActivity` imports the disc and has the switches for JIT and debug mode; `GameActivity` is the game, in a process of its own that ends with it.
- HOLD MENU goes back to the first screen. L, R and SELECT together defuse a module in debug mode, on every system; on a phone there is a button.
- The black before a bomb was the game loading its sounds one step per picture. `src/game/quick_loading.cpp` takes all the steps at once, on every system.
- Movies are decoded by the device, with MediaCodec (`src/app/android_movie_decoder.cpp`). When it cannot, they are skipped and the reason is written on the picture.
- Android 10 or later.

## Buttons on the screen
**Status: done**, to be tried on a phone. The owner says, game by game, what else to show.

Criteria:
- Only the buttons that serve are shown, so that the picture stays free. START, Cross, Triangle and the D-pad are always there. Menus show everything except L, R and the stick. Each minigame adds its own. There is no LITE/FULL choice.
- A file says what each minigame shows.
- Using real buttons (gamepad or keyboard) hides them all. On Android HOLD MENU and the frame rate stay. A touch anywhere else brings them back.
- Only where the picture itself can be touched (menus, the choice of a module, and the minigames of "Touching the game"), four taps on it, or a finger that stays on it for about two seconds, without using a button in between, make them fade away. Then a gamepad at the top left brings them back for good, and START is one button with HOLD MENU at the top right, "START - HOLD MENU": a tap is START, holding it opens the menu. With the other buttons on the screen the two are apart. In the other minigames the buttons come back by themselves, and go away again after them. So the player also learns which minigames can be touched.
- The first time the buttons are away already: touching the picture is the natural way to play (owner). Then the game remembers if they were away, and starts again like that. Using real buttons does not change it.
- Some buttons stay also when the others are away: DEFUSE in debug mode, and the four that Audio Pulse is played with.
- The frame rate at the top does not stop a finger: what is under it can be touched.
- While the robot of Robot moves there is a CANCEL button in the middle, which is Triangle, also when the others are away.
- Evasion and Balls also show the stick, which is easier than the D-pad there: Balls leans the board as much as the stick is moved.
- In the movies at the start, and in the scenes that the game draws between bombs, there is only SKIP, in the place of START, where it covers nothing. It is Start, which skips them on the PSP too. At the start one SKIP is enough for all the movies, and nothing is shown over the picture until the main menu.
- Android: with FPS COUNTER on, the frame rate and the amount of translated code are at the top, as in hell2k. `JIT 33236b` counts the pieces translated so far, not how full the memory is; `×2` after it says that the memory was full once and translation began again.

How it is made:
- `config/controls.json`: `always`, `menus` (also pauses), `scenes`, `touch` (where they may hide), `kept` (those that stay), `cancel` and `minigames`, by the names of `src/game/minigames.hpp`. The first list comes from the texts of the game's own tutorials. It is in the APK and beside the page.
- The program knows the minigame from the object that the game updates (`DirectTouch::minigame`), and menus, scenes and the bomb seen from outside from the objects that exist (`src/game/game_state.cpp`). A movie file is playing while the game asks for its pictures (`Session::minigame`).
- Android: `TouchOverlayView.java`, adapted from hell2k. In debug mode a DEFUSE button replaces L, R and SELECT together, which a minigame may hide. Web: `chooseButtons`, `showButtons` and `putAway` in `web/app.js`.

## Touching the game
**Status: done** on Windows, web and Android, with a finger or the mouse, in all sixteen minigames. The owner tried most of them on a phone and keeps them: "incredibly more comfortable". What was tried is in [COMPATIBILITY.md](COMPATIBILITY.md#minigames).

Criteria:
- Puzzles that suit it are played with a finger on the picture: tap a square to turn it by 90 degrees, drag the mirror sideways.
- A bomb of the story can be reached, and its modules chosen, without any button on the screen: menus, briefing, the bomb seen from outside, pause and results.
- Where the finger is a stick (Evasion, Balls and the crank of Pulleys), the stick is drawn where it came down. Its base stays there, only the knob follows the finger, and it goes away with it.
- Every ball of Balls can be reached, also when the camera does not show it.
- It keeps working later in the game, where the board is larger and seen from another place.
- The buttons go on working as before.

The commands of every menu and minigame are in [TOUCH.md](TOUCH.md).

How it is made:
- `src/game/direct_touch.cpp`. Nothing is measured on the picture: at every touch it reads from the game's memory where the camera and each piece are, and works out which piece is under the finger. Tried with 15, 45 and 65 tiles.
- It then presses the PSP's buttons, so the game does the rest: light, sound and rules. For a tap it puts the cursor beside the piece, takes one step with a direction and presses Cross, about a fifth of a second in all. A second tap waits for the first.
- The mirror is heavy in the game, and keeps its weight: it is steered with left and right, braking in time to stop under the finger.
- `src/game/board_touch.cpp` has the puzzles where the finger chooses a piece, shows a place to go to, or is a stick. Train, Mirrors, Matching Pairs and Balls ask one function of the game which piece lies in a direction: `src/game/piece_choice.cpp` lets it answer with the piece that was touched, so one press is enough and the game moves its own light. Each button is pressed until the game's memory shows that it was heard, because after a direction the game ignores most buttons for a third of a second.
- Maze Chase, Mirrors and Pulleys keep their board in memory as a grid. The way to the finger is the shortest on the free cells, worked out again at every step; a place that cannot be reached becomes the nearest one that can. The enemy is not avoided: that is the player's part.
- Balls has a camera of its own, and the game already leans the board in proportion to the stick: only the D-pad moves it in jerks.
- Tried with a simulated finger on the first puzzle of Special for each, and on a later and larger one for Mirrors, Balls, Robot, Train, Maze Chase and Pulleys.
- A detector is selected with L and moved with the D-pad, five places on each rail.
- Menus: `src/game/menu_touch.cpp` reads the entries, where they are, which are grey and which lies beside which, and presses the directions of the shortest way, then Cross. A tap while a menu appears waits for it. On the bomb, up to three steps wait, because the game ignores the buttons while it turns.
- Android: the game is always on its side, also when the phone does not turn its screen by itself.
- The rods: a finger that stays a tenth of a second in the middle of the picture holds the stick down; before that it may still be a swipe.
- The stick under the finger is drawn by the page and by the Android app, from `Session::finger_stick`.
- A tap outside the board does nothing.
- To test it without a touch screen, the text commands `touch` and `drag` of `--remote` send SDL's touch events to the Windows program.

## Web portal
**Status: done.**

Criteria:
- The same structure and level of detail as the pages of hell2k and smashset-forever. The user experience is not invented here: it follows hell2k's `docs/WEB_PORTAL.md`.
- On top: Memory Card, Download, GitHub. Then the game with its bar, the Memory Card, controls and general information, native downloads, and a footer with the donation link.
- A first visit in two steps: choose the ISO, play. Later only a large Play. The rare options stay in Extra Options.
- Notices for Firefox and for phones, which can be closed for good.
- A theme of its own, chosen by the owner, without pictures of the game.

Details:
- Theme "lab", described in `DESIGN.md`: the page is the bronze laboratory of the main menu, the window of the game is the violet dusk inside the bomb framed by its petrol-blue tubes, and buttons and states are the amber display of the modules.
- Full screen with F or F11: the bar with the options stays on top. On a touch screen, HOLD MENU opens a menu with everything the bar has.
- The Memory Card shows the three profiles of the save with their progress, and exports and imports it as a ZIP. Before replacing a save the page says what would be lost.

How it is made:
- `web/index.html` is a template; `stage_page` in `build.py` fills it from `config/web-portal.json` and adds the style and the sync of hell2k from the submodule.
- `web/saves.js` reads the save as `SAVEDATA.md` describes it. It is one object that works also in Node, where the tests try it.

## Android launcher
**Status: done.** Not yet seen on a phone.

Criteria:
- The web page as an app: same theme, same parts, same words and order. When the game is there it starts at once, and this is the screen the player finds on the way back.
- Setup in two steps, then one large Play. Change or remove the ISO.
- Memory Card with the three profiles, ZIP export and import, sync when there is a relay.
- Extra Options: frame rate, resolution, FPS counter, JIT, debug mode.
- Controls, general information, donation, releases, compatibility and version.

Details:
- The stage comes before the Memory Card, unlike hell2k's launcher: with three profiles the card is tall, and would push Play off the screen.
- The saves also appear in Android's Files app, where they can be copied from and to a PSP. The game files do not.
- A ZIP made by the app opens in the page, and the other way round. The save that an import replaces stays beside it as `.bak`.

How it is made:
- `LauncherActivity.java` builds the screen, `Look.java` is `web/themes/lab.css` in Java, and texts are in `strings.xml`. Links and relay come from `config/web-portal.json`.
- Frame rate, resolution and FPS counter are in the game's own `settings.txt`, so the OPTIONS menu of the game shows the same values.
- Sync and Files app are hell2k's, taken from the submodule while building. `patches/0012` moves what concerns one game into four classes, and ours are in `android/app/src/main/java/org/hell2k/app/`.
- `tests/test_android_saves.py` checks that app and page read the same save in the same way.

## Data kept in the browser
**Status: done.** Not tried in Safari or on a phone.

All sites of one owner on `github.io` are one origin for the browser: they share storage, its limit and the permission to keep it.

Criteria:
- Every name begins with the project's: `bomb2k5-` for keys, files and caches, `/bomb2k5/` for the folders of the saves, whose path is also the name of their database. Page, program and sync use the same folder. A name that changes hides the saves already there: ask the owner first whether to move them.
- The page asks the browser not to delete its data by itself: on Play, after an import, after a save received by the sync. Never while loading, once per visit, and the game starts whatever the answer is.
- The Memory Card says whether the data is protected, and that clearing the site's data deletes the saves anyway.
- The ISO is kept only if the player ticks the box, which shows how much space it takes. A button removes it and leaves the saves.
- Nothing ever deletes everything: not `localStorage.clear()`, not all databases or caches.

| Name | Where | What |
| --- | --- | --- |
| `/bomb2k5/ms0`, `/bomb2k5/ms0_debug` | IndexedDB | Saves, and those of debug mode |
| `bomb2k5-disc.iso` | Private files (OPFS) | The ISO, if the player asks |
| `bomb2k5-settings` | localStorage | Options |
| `bomb2k5-mc-peers-v1`, `bomb2k5-mc-device-name` | localStorage | Devices of Memory Card Sync |
| `bomb2k5-notice-dismissed`, `bomb2k5-storage-asked` | sessionStorage | This visit: notice closed, request made |

How it is made:
- `web/storage.js`, adapted from hell2k's. `patches/0015` lets the sync tell the page that a save has arrived.
- The service worker only adds headers and keeps no cache.
- `tests/test_web_storage.py` reads the scripts of the site, hell2k's included, and refuses a name without the prefix or a way to reach the data of others. It also tries the request granted, refused, missing and failing.

## Memory Card Sync
**Status: done on web, Windows and Android.** The owner tried it on 2026-12-25 and it works well. Not in the Linux and macOS programs.

Criteria:
- Two devices exchange the save with a code of six characters, then find each other again by themselves.
- Any version with any other: web, Windows, Android.
- The save is encrypted from device to device. The service in the middle cannot read it and does not store it.
- Before a save is replaced, the screen says which profiles would be lost. The old save stays beside the new one as `.bak`.
- On Windows it is the entry `SAVE SYNC` in the game's OPTIONS menu, and works with buttons, keyboard, mouse and touch.
- Without an address in `relayUrl` nothing about it is visible.
- Never the saves of debug mode.

How it is made:
- The service is [relay-save-now](https://github.com/VFansss/relay-save-now), shared by all the owner's projects. This repository has only the address, once, in `config/web-portal.json`; `tests/test_relay.py` guards that.
- The page uses hell2k's own script. `patches/0011` lets another game say where its save is, how to read it and how to draw it; the encryption labels have the name of the project, so two games never mix.
- The Android app has the same sync, with hell2k's Java engine. Checked on a computer against the page, in both directions.
- Windows has hell2k's C++ engine, opened to other games by `patches/0016`. `src/game/save_summary.cpp` reads the profiles, `src/app/sync_screen.cpp` is the behaviour of the screen without network or window, `src/app/sync_link.cpp` joins it to the engine, and `overlay.cpp` draws it. `tests/test_sync.cpp` tries the screen with a pretended device.
- The game stands still while the screen is open. After a save has arrived the Windows program starts itself again, because the game keeps the old save in memory and would write it back.
- Checked with the published service, page and Windows, in both directions: the same number on both, the warning about the lost profile, the save received and loaded by the game, the old one kept, the restart, and a second connection without a code.

## Debug mode
**Status: done** on Windows and web.

Criteria:
- Web: a checkbox. Windows: the Konami code in the main menu (up, up, down, down, left, right, left, right, Circle, Cross), confirmed by a sound.
- Android: a switch on the first screen.
- Its saves are separate from the normal ones, exactly as in hell2k.
- Every mode is open from the menu, with any profile: all the bombs, Arcade, Challenge and Special.

How it is made:
- The code counts only while the menu music plays, which is how the program knows that the player is in the menus (`src/game/debug_mode.cpp`). The game does not receive the last Cross.
- Saves go to `ms0_debug`, beside `ms0`, from the moment debug mode starts. It stays on until the game is closed or the page is reloaded.
- `open_everything` in `src/game/cheats.cpp` sets to 1 the values of `SAVEDATA.md` that open bombs and modes, in the profiles in memory and at every frame, so also in a new one. They end up in the debug saves only. CONTINUE in the story then means Bomb 10: use SELECT A BOMB for the others.
- It unlocks a command that defuses the current module: F10 on Windows, a button on the web.

## Seed of the bombs
**Status: done** on Windows and web.

Criteria:
- `--seed 1234` on Windows and `?seed=1234` in the address of the page make a bomb repeatable: same number, same bomb.
- Debug mode shows the seed of the bomb being played, so that it can be played again.
- Without the option every bomb is new, as in the original.

How it is made:
- The puzzles take their random numbers from a generator that the sparks of the menus use too. The same bomb would then need the same time spent in the menus, so puzzles get a generator of their own (`src/game/bomb_seed.cpp`), which restarts from the seed when the script of a bomb begins, in the story and in arcade mode (there we saw the seed start, but did not compare two games). Everything else keeps the game's.
- Without the option each bomb gets a new seed of at most six digits, easy to type again.
- Windows shows it for six seconds when the bomb starts and in the F1 menu; the page shows it under the options.
- Checked: two runs with seed 1234, one of which waited longer in the menu, gave identical pictures of the first two modules; seed 77 gave another mirror puzzle. The first module, the gears, was the same with both seeds. The browser gave the same mirrors as Windows with seed 1234.

## The only profile is chosen alone
**Status: done**, tried on a phone by the owner.

Criteria:
- When there is one profile, SELECT PROFILE goes on with it by itself: at the start, and every time the game comes back there after a bomb or a puzzle, for example leaving a challenge from the pause.
- With two or three, or none, the player chooses as before. Going back there with BACK from the main menu leaves the choice to the player too, so a second profile can be made.

How it is made:
- `src/game/menu_touch.cpp` presses Cross on it, again and again until the menu listens; the names come from `only_profile` in `src/game/game_state.cpp`. A button or a finger of the player stops it.

## Name of the profile
**Status: done** on Windows and web. On Android it waits for a try on a phone.

Criteria:
- When the game asks for the name of a new profile, the player writes it instead of being "Player" for ever.
- Each system in its own way: a native window on Android, a small window in the page on web, and on Windows a keyboard of ours on the screen, so that a gamepad alone is enough (a Steam Deck, for example).

Details:
- On Windows the directions move, Cross writes, Square deletes, Triangle is the space, L and R are Shift, Start ends and Circle goes back. The mouse and a finger press the keys, and a real keyboard simply types: Enter ends, Esc goes back.
- The first letter is a capital, the next ones small, as on phones.
- Without typing the name is "Player", shown in grey. Going back returns to the choice of the profile.
- The game goes on behind it, with its music, but receives no buttons.

How it is made:
- The PSP has a keyboard of the system, `sceUtilityOsk`, which the game opens. `src/game/player_name.cpp` answers in its place, tells the platform that a name is wanted and leaves the game waiting until it comes. It removes what the game cannot write and what is too long.
- `src/app/name_keyboard.cpp` is the behaviour of the Windows keyboard, `Overlay` draws it. `GameActivity.askName` is the window on Android, `name-modal` the one of the page.
- Automatic tests are not asked, unless they use `--ask-name`.
- Checked in the real game on Windows: name with capitals, digits and signs, going back, and the name in the list of the profiles.

## Simulated clock
**Status: done** for the window and the headless runner. For automatic tests only.

Criteria:
- Time moves in the same way at every frame, so that two runs with the same commands are equal.
- Normal play keeps the real clock.

How it is made:
- `--simulated-clock`. In the runtime (`patches/0010-simulated-clock.patch`), time comes from the instructions the game has run instead of the computer's clock, the graphics finish each list before the game goes on, and the date always starts from 1 January 2020.
- `draw 0` among the commands of `--remote` skips the drawing, to reach a scene sooner.
- Checked: two runs at the same time from the opening movies into the first bomb: the 32 MB of memory at four points and the pictures at three were identical.

## Screenshots
**Status: done.**

Criteria:
- As many as in the README of hell2k (six), in `media/` and in the `README.md`: main menu, options and different puzzles.

How it is made:
- `media/screenshots/`, 480 x 272 as on the PSP, taken with the two features above.
