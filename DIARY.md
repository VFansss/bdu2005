# Diary

What was done, what worked, what did not, and how it went. Newest day last, times are local. Technical lessons that others can reuse are in [docs/LEARNINGS.md](docs/LEARNINGS.md).

## 2026-12-24

### 01:18 to 01:30: from nothing to the first menu
- The disc is the USA edition, and its executable is not encrypted: no decryption step for players.
- hell2k became a submodule used as a library instead of a copy. The game started at the first serious attempt.
- Four stumbles, each with a small cause: Sony libraries mistaken for the game's code, a Memory Stick reported as missing, a waiting loop that ate the time of every other frame, and file reads reported as finished over and over, which stopped the music thread and then the game.
- The interpreter alone keeps up in WebAssembly too, but with little room. hell2k's JIT makes this game slower, for reasons still unknown.

### 01:30: the plan for the night
The owner went to sleep and asked for: a reliable window on Windows, a bomb loaded and some puzzles solved, a stable base to work on, then the web version. Steady 30 FPS, or 60 if possible, without glitches or crackles.

### 01:41: the window
- The start of the game moved into one `Session`, shared by the test runner, the window and later the browser.
- Wrote the window: OpenGL picture on its own thread, sound with a small reserve that follows the sound card, keyboard and gamepad, import of the player's ISO by dropping it on the window.
- First build in progress; it also compiles SDL3, so it takes minutes. Nothing tried yet.

### 01:55: the window shows the game
- This computer is a virtual machine without a graphics driver, so the OpenGL window refused to start. Useful bad luck: the program now tries OpenGL 3.3, then OpenGL ES through ANGLE, then draws in software. All players get a picture.
- Software: title screen at 30 FPS without sound gaps, close to the limit of this machine. ANGLE: same picture, cleaner edges, higher resolutions possible. Tried with Firefox's own ANGLE copied to an ignored folder; nothing of it is distributed.
- Stumble: the GPU pictures came out black while the speed looked perfect. Only my screenshot was wrong (ES does not read back `GL_RGB`). Lesson: a good frame rate says nothing about the picture.
- Changes to hell2k are now ordered patches, saved and applied by `build.py`.

### 02:05: inside the first bomb
- The test runner can now be driven while it runs: commands come from a text file (`--remote`), so I look at a picture, decide and press. Runs are not repeatable to the frame, so scripts written beforehand were not enough.
- First real crash of the game: skipping the introduction with START read freed memory. The game tells the music thread to stop and immediately loads the next scene over its memory. A UMD drive needs seconds for that and the thread leaves in time; our reads were instant. Reads now cost emulated time, at about six times the speed of the real drive.
- "Story - Bomb 1" loads: timer, score, the bomb in 3D, "Select a starting location".
- Owner's note: this machine has no GPU. Drawing times measured here say nothing about a normal computer, so CPU and graphics are measured apart.

### 02:15: a puzzle solved, and a cheat for the others
- Solved the first wiring puzzle by hand, from pictures: eight tiles to turn until the colours match, with the bomb throwing a screw in the way. All terminals green, 650 points, module defused.
- Found the timer in memory, then the function that every kind of puzzle calls when it is solved. There are seven kinds. The cheat calls that same function, so score, animation and progress stay the game's own. F10 in the window, with `--cheats`.
- A dead end: the text "Skipped!" in the executable looked like a developer's cheat, but it only skips tutorial messages.

### 02:20: the first bomb defused, start to end
- All ten or so modules of "Story - Bomb 1" one after the other: mirrors and lasers, coloured wires, gears and belts, a memory game. "Mission Complete", then the cut scene of the second mission. Running out of time also works: explosion, game over, try again.
- The sound had a wrong instrument: the counter of interruptions always said zero, because SDL keeps a few samples and its queue is never empty. Now it counts, and when the computer is too slow the sound slows down a little instead of crackling.

### 02:30: 60 frames per second
- A profile of the game shows no hot spot: the time is spread over almost 4,000 small pieces of code. Nothing to optimise by hand, so I looked at how the game limits itself instead.
- The engine computes its step as 3000 divided by a rate kept in memory, 30. With 60 there, the game really draws 60 different pictures a second, and its clock still runs at the right speed. One number.
- It costs twice the processor time, so it is automatic: 60 while the computer keeps up, a steady 30 when it does not. This virtual machine stays at 30.


### 02:45: a small gain in the interpreter
- The interpreter decoded the less common instructions again every time they ran. Keeping the decoded form saves 5-9% of the processor time. I expected more; real gains need generated code (a JIT).
- Next: the browser.

### 02:55: the game runs in the browser
- Own page and small program: choose the ISO, press Play. The disc is read a piece at a time from the player's file, saves stay in the browser, sound has its own small reserve, touch buttons and gamepads are there.
- It worked almost at the first try: movies (black for now), 3D menus, new profile, introduction, first bomb, save. The picture is sharper than on the PSP, because it is drawn at the size of the window.
- Stumble: automatic mode chose 60 FPS while the picture was crawling. In a browser the graphics card works after the call returns, so the measured time was near zero. Now it also looks at how late the browser calls back.
- The real problem is the processor: about 20 ms where 16.7 are available, so the first bomb runs at 78% speed on this machine. Next: find out why the JIT makes things worse instead of better.

### 03:45: full speed in the browser
- The JIT that came with hell2k translates tiny pieces and spends its time going from one to the next. I wrote a new one that translates whole functions of the game into WebAssembly while it runs, in the background.
- Before showing it the game, I made it compete with the interpreter on random programs. It found a dozen mistakes, the last two very well hidden, in the way vector instructions pass settings to each other across a jump. My first explanation for those was wrong (I blamed the test), and shrinking the failing programs automatically settled it.
- Then the real game worked at the first try. First bomb: from 78% to 100% speed, 30 FPS, the processor needs about 10 ms instead of 20.
- Next: the glue between translated functions now costs a quarter of the time. Less of it could mean 60 FPS in the browser too.

### 04:45: a whole bomb in the browser, and an honest look at speed
- Bomb 1 defused start to end in the browser with the cheat, then the cut scene and the beginning of Bomb 2. Explosion, game over and "try again" work too.
- The file of the page went from 20 to 2.2 MB: a cache of the interpreter was stored in it, full of zeros and ones.
- The glue between translated functions was a false trail. I removed almost all of it and the time stayed the same, so I threw the change away.
- The good surprise: with the processor free, Bomb 1 at 60 different pictures a second needs less than 5 ms out of 16.7. In the browser on this machine it does not show, because without a graphics card Chrome uses more than half of the processor to imitate one. The owner had warned about it. A normal PC should hold 60.
- The automatic mode now also counts the pictures: if 60 comes out uneven, it goes back to a steady 30.

### 05:20: other browsers, and the opening movies
- The page works in Firefox and WebKit too. WebKit sometimes refuses to read a piece of the file and accepts a moment later, so now the page asks again. After closing and reopening, the copy of the disc and the save are still there.
- The opening movies now play, with sound, in the browser and on Windows: the Eidos logo in the water, one of two Core Design logos. They were black for two reasons: the decoder received pieces of pictures instead of whole ones, and the game thought that the movie had ended because we read it too quickly.
- Two details found by comparing the two versions: colours too bright on Windows (the movies use the full range), and a thin diagonal line in the BDU logo when it fades, a very old mistake of software drawing. Both fixed.
- A burst in the recorded sound looked like a crackle. It is the original effect, when the logo takes its colour: the decoder reports no error in any frame.

### 05:35: a long unattended game, and the player's name
- An automatic player has been moving at random and skipping modules for more than 25,000 frames (7 minutes of play): Bomb 1 finished, most of Bomb 2 done, no crash and no error. Bomb 2 also has other puzzles and another room, and they look right.
- "New game" opens the PSP's system keyboard to ask for a name, and nobody answered. Now it closes by itself with the name "Player", which ends up in the save. Typing your own name is for later.
- A suspect cleared: I thought that saves carried the title of another game. They do not; the right one was there already.

### 05:50: the package tried as a player would, and faster drawing
- I tried the finished Windows package instead of my working copy, and it was slower than I believed: 68-95% speed in the bomb and in the pause menu, with 74 sound gaps in 100 seconds. Without a graphics card the processor draws everything, and only one of the six was doing it.
- Now all six share the picture, in horizontal bands. Same places, same machine: 98-100% speed and 5 gaps, at scene changes. I drew 6,000 groups of triangles in both ways and compared the memory: no difference.
- The explosions were made of squares: software drawing did not smooth textures as the PSP does. Now it does.
- One of my measures was empty: "no sound gaps" on a machine that at that moment had no sound device. The earlier ones used a simulated device and still hold.
- The automatic player reached 51,000 frames (14 minutes) without a crash: Bomb 1 finished, then Bomb 2 many times, with explosions, bonus games and game over. I have not seen it finish Bomb 2.
- The README still said that there was nothing to play. Corrected.

### Later the same morning: options inside the game
- The owner tried the Windows version and liked it. New requests: more options, a debug mode as in hell2k, and then the options in the game's own OPTIONS menu instead of a menu of mine.
- The game was kind: its menus are lists in memory, so I add entries by copying HIGH SCORES. The game does the drawing, the orange of the selected one and the fade.
- Three stumbles: the text was "STRING NOT FOUND" until I found that the game has room for more tables of texts; then the entries were invisible, because I had copied them in the middle of a fade; then two were orange at once.
- My test scripts kept ending in the wrong menu, once even in a new game (on a copy of the save). Now they read from memory where they are. A browser of mine left open from an earlier test was also slowing everything down.
- The first idea was a separate page for the settings. The owner's was simpler and better: Cross on the entry changes it.
- `docs/FEATURES.md` now lists what the owner asks for.

### Late morning: grainy metal
- The owner noticed that the balls, the mirrors and the bomb in the menu looked like static. They should be chrome: a small picture of a reflection, wrapped once around the object. We repeated it hundreds of times, because the game enlarges its models and we did not allow for it.
- Fixed for Windows and web. Seen: the bomb in the menu and in play, and the balls. The mirrors did not come up in my run.

### Midday: bombs that repeat, and the pictures for the README
- The owner's idea of fixing the seed was right, with a surprise: the sparks of the menus use the same random numbers as the bombs, so with the same seed a bomb would change if I waited one second more. Now the bombs have their own numbers, which restart at every bomb.
- To find where a bomb begins I followed the random numbers back to the game's scripts, whose commands have readable names (`bomb_start`, `bomb_select_random_component`). The most useful find of the day.
- The simulated clock worked at the first try: two runs, 32 MB of memory compared at four points, not one byte of difference.
- My tests were slow, and three at once made it worse. Keeping one game open and sending it commands was the answer.
- Six screenshots in the README. The mirrors, which I had not seen since the fix of the metal, look right.
- In the browser, seed 1234 gives the same mirrors as on Windows. The laser was turquoise there and white here: I feared a drawing mistake, but the same frame drawn in both ways is the same. It blinks.

### Afternoon: a new name
- The project is now called bdu2k5 instead of bdu2005: the owner likes it more, and before the first release it costs little. Programs, folder of the saves, browser storage and repository all change name. Old test saves are not deleted, but the program no longer looks for them.

### 13:00 to 14:30: the save, and a first look at the whole game
- The save turned out to be simple: a signature, three profiles, and values named by a number. Once I found how names become numbers, every value got its real name. The order alone would have given me wrong ones.
- Then the save paid for itself: with everything open, I could try all the modes. Arcade works to the end at all four levels, every Challenge and Special opens, eight story bombs out of ten reach their end, and the ending plays.
- Bombs 8 and 9 were not finished. My automatic player wanders at random and left modules behind; I do not know whether something is blocked.
- A stumble: I tried to speed it up by completing modules that had never been opened, and the game crashed. My fault, not the game's.
- Almost everything was completed with the cheat. It says that the puzzles load and look right, not that they are fun or even solvable: that needs somebody to play.

### 14:00 to 15:45: phones
- The owner wants Android, with the translator there too, and will judge the frame rate on real devices. None for Windows.
- Instead of a second translator I taught the first one another language: its WebAssembly functions become ARM64 code. This computer has no ARM processor, so an emulator of only the processor runs the result. The real game reached the first bomb that way, slowly, and its pictures are the same as the interpreter's to the last byte.
- The comparison paid at once: it showed a rare mistake that the web version had too, a lost minus sign in front of zero.
- The Android emulator did not want to start here, because this computer is a virtual one itself. An older version of it, with three settings changed, does. It is very slow, but the app installs, refuses a wrong file, imports the disc and shows the game with its buttons.
- A scare that was mine: START looked stuck. My own test had been cut off between press and release.

### 15:45 to 17:00: fingers on the puzzles
- The owner's "pure madness" works: tap a tile and it turns, drag the mirror and it follows. The game keeps the camera and every piece in memory, so the program asks where things are instead of guessing from the picture.
- The owner worried about later boards with many more tiles. Tried on 15, 45 and 65, and in the last bomb of the story: right tile every time.
- The mirror is heavy and used to slide past the finger. Now it brakes in time.
- Several tests went to the wrong menu: with a window the opening movies play, so everything comes later than in the runner without one.
- Two mistakes of mine on Android, found by reading again. I believed that the picture in the emulator came from OpenGL ES 3: it was the processor drawing. And a setting of mine kept fingers from ever reaching the puzzles there.
- The emulator went on taking time, and the owner put an end to it: phones are for the owner to test. Fingers are now simulated in the Windows program, one minute instead of fifteen. I should have proposed it earlier.
- Debug mode now opens the whole menu, so the owner can try every puzzle at once. I had said "just go to Special", forgetting that it opens only after the story: my test save had everything open.

### 17:00 to 19:30: the phone answers
- The owner tried the app: excellent frame rate, and touch makes the puzzles "incredibly more comfortable". It stays.
- But a puzzle started after 4 or 5 seconds of black. My first idea, that the translator works only between frames, was true and not enough: at the start of a bomb the numbers did not move. Counting which code was still interpreted showed the real cause: the memory for translated code was full, and nobody said so.
- The detectors of Detonator Lasers follow the finger too. Trying it in the real game showed a mistake that the unit test had not: the first cell touched afterwards was the wrong one.
- The buttons on the screen now depend on the minigame, hide with real buttons, and fade away when the player keeps touching the picture. The last one is the owner's idea, with a small hand to bring them back.

### 19:30 onwards: a page worth opening
- The web page was a sketch. Now it has the structure of hell2k's: the same places for the same things, because the owner said that there is nothing to invent there.
- The theme was the hard part. Three proposals, all rejected: two too aggressive, one lifeless. Three more, made from the game's own screens: the owner could not choose between two of them, so I joined them. That one they like very much, except for some green, now amber.
- The Memory Card shows the three profiles, makes ZIP copies, and can pass the save to another device through a relay that cannot read it.
- Trying everything with two browsers found three mistakes that looking at the page did not: the menu for touch closed when the finger that opened it was lifted, a received save appeared only after reloading by hand, and pages opened together lost files, because our small test server accepted only five connections in its queue.
- Then the same for the Android app: same colours, parts and words. I cannot see a phone from here, but a tool that draws Android screens on the computer gave me pictures without the emulator, and the app exchanged a save with the web page in both directions.

### While the owner is at dinner
- The last sound gaps are gone: 8 in 5,000 frames before, none now. The game was allowed 40 ms for each frame, but nobody looked at the clock often enough, and loading a scene could hold everything for a third of a second.
- New profiles can have a name at last. Windows was the hard one: a gamepad cannot type, so there is a small keyboard on the screen, drawn by us. The phone has its own window and the page another. The game used to propose "Player", which everybody would have had to delete first: now it is only a grey hint.
- Bombs 8 and 9 were never blocked. My automatic player pressed at random, too fast, and did not know that some modules are locked until the one beside them is defused. This time I walked through them step by step and both reached "Mission Complete", with a short scene after the ninth that nobody had seen here: the team flies away, one of them seasick.
- Wrote down the theme in `DESIGN.md`, with what the owner rejected and why. A test compares its colours with those of the page and of the app, so that they cannot drift apart in silence.

### After dinner: the whole game with one finger
- The owner asked how one could possibly choose the modules of a bomb without buttons. By touching the bomb: the arrows, the module in the middle, or dragging it. And since the menus are few, those too, with YES and NO, the volume and the records.
- The detonator at the end is now what it looks like: rods to pull with a finger. A bomb went from the title to "Mission Complete" without a button, except for the one that skips the scene and the modules that I did not play.
- Trying every menu paid off. Taps were lost while a menu was still appearing, YES counted as NO, BACK did not leave the records, and on the last screen the entries were not where I thought they were.
- During a scene all the buttons go away, and START becomes SKIP. The owner asked for the movies at the start too: Start always skipped them, only the button was missing.

### Christmas: a clearer name
- The project is now called bomb2k5. BDU was a nice quote from the game, but nobody would have understood it. Nothing was published yet, so it cost little: the code, the page, the app and the repository all changed name. For a phone it is another app, so saves made with the old one must be exported first.
- The table of the minigames said the same thing twice, and its pictures did not appear in every viewer. Now it is shorter, the pictures are plain Markdown, and the touch commands have a page of their own, `docs/TOUCH.md`.
- The black screen before a bomb was still there on the phone. This time I measured before believing: the game was not slow, it was waiting. It loads a dozen small sounds, one little step for each picture it shows. Now it takes the steps together: from 4 seconds to about 1.
- My automatic player got lost in the menus several times, because they now arrive earlier than its script expected.

### Christmas afternoon: seven more puzzles for a finger
- The owner played all of Special on the phone and came back with a list: how each puzzle should be touched, a better sign than the hand, and START out of the way. Nearly everything could be done as asked. Pulleys waits for its turn.
- I expected Maze Chase to be the hard one, turning a finger into precise directions. It was the easy one: the game keeps the maze as a grid, so the robot finds the way to the finger by itself. The same trick moves the mirrors.
- The stubborn part was elsewhere. Buttons pressed in good order were sometimes ignored, and I blamed the length of the press, the camera, and my own coordinates (twice rightly) before measuring: after a direction the game is deaf for a third of a second. Now each button is pressed until the game shows that it heard.
- The Robot at 25 pictures a second was my own caution. The program saw the stumble of the loading, decided that the phone was slow, and did not try again for 40 seconds.
- Deflector never put its buttons away because it is played with one finger that never leaves the screen, and I counted taps.

### Christmas, later: the rest of the puzzles
- Mirrors, the one I feared, came back with four smiles. Train came back broken: one tap, half a dozen switches. My test had passed because it ran at 30 pictures a second and the phone runs at 60, where the sign I waited for never shows.
- Matching Pairs, Moving Cups and Nodes can be touched now, and Audio Pulse keeps its four buttons. A detonator rod is pulled by holding a finger on it, as anyone would try first.
- With one profile the game no longer asks who is playing. It took three attempts, because the menu is deaf when it appears and says nothing about it.
- My automatic player lost its way once more, because the menu it expected was not there any more. I also left some of its scripts running, and they slowed everything down until I noticed.

### Christmas evening: Pulleys, and a sound that crackles
- Six more puzzles came back from the phone as perfect. Pulleys was the last one without a finger: tap a gear, tap where it goes, turn the crank going round. The way through the grid was already there, from the mirrors.
- The robot of Maze Chase "went mad" at some touches. It did: it was turning left and right for ever, because I asked it which way it was facing while it was still turning.
- The stick of Balls now stays where the finger came down. The skipped movies no longer make the buttons flash, and a lone profile is chosen every time.
- The owner suspected that a full cache made the sound crackle with the laser mirrors. The number at the top only counts, so it could not say. What I found instead is that music and effects together were too loud for 16 bits and were cut. The volume now goes down for a moment. The silence after Challenge 10, though, I never managed to hear, not even slowing everything down: it stays in the backlog.

### Christmas night: the intro that skipped itself
- The owner looked for the "skip intro" option that made the phone skip the opening movies. There was none: the movies had simply never played there. The program asked the phone for any order of colours, then accepted only two names for it, and the emulator happened to use one of them.
- Now it reads the description of the picture, and there is a real Skip intro in the options of all three versions. Whether the movies play on a real phone, only the phone can say.

### Christmas night, later: whose data is it?
- All the owner's pages on GitHub share one storage in the browser. Every name here already began with `bomb2k5`, so no save had to move. What was missing: a request to the browser to keep them, and a test that guards the names.
- The ISO is no longer kept unless the player asks: 114 MB taken from every other page was not a choice to make for them.
- Tried in Edge and Firefox with the real game, next to invented data of another site, which survived. My first test of the request was wrong because my pretend browser forgot its own answer.

### Christmas night, later still: a save that travels
- The sync had been ready on the page and on Android for a day, waiting for a server. The owner moved the server out of every project into one shared service, so here the server went away and one address took its place.
- Windows had no sync at all. It now has `SAVE SYNC` in the game's own menu: code, number to compare, the two memory cards side by side, and a warning about what would be lost.
- Tried with the real game and a browser, both ways, and once more without a code. The program also starts itself again after a new save.
- Most stumbles were in my trial script: the code of six letters expired while I was reading it from a picture, and twice the script pressed one button too many and I suspected the program.
- Not tried: a real phone. The owner has it.

### The day after: a crash that hides
- The owner found three things on the page: sound that sometimes goes away when a level loads, a crash while Pulleys opened, and no touch commands. I could not make the first two happen, and I tried for long.
- Two good suspects fell. The memory of the page looked too small for the cache of the disc, until I measured it. And a crash I was happy to see was only my test closing the game before its work was finished.
- What I did repair I found by reading: an error inside the game froze the page without a message, an error in the touch code could take the whole game down, and nobody woke up a sound that the browser had put to sleep. If it happens again, the page will at least say why.
- The CI was red on Linux and Android for two small reasons: a function with the same name as one of the standard library, and a script without permission to run.
