# Learnings

Hard-won lessons, for this project and for whoever comes next. Read it before starting work, and add to it in the commit that solves the problem. Mark titles **Important** (read before touching the area) or **Reusable** (useful beyond this game).

## Lessons

### Sony libraries on the disc can be plain ELF files [Reusable]
- Symptom: `module LIBATRAC3PLUS.PRX has no recompiled code`, and the guest stops in its first frame.
- What misled us: hell2k takes every unencrypted PRX for the game's own code. Here eight of the fifteen in `USRDIR/MODS` are Sony libraries in the clear.
- Fix: `src/game/smart_bomb.cpp` answers the module calls itself, because all fifteen are Sony's and already emulated.
- Verified by: the game loads all of them and reaches its first menu.

### Waiting by asking the time burns every frame's budget [Reusable]
- Symptom: every other frame takes exactly the time budget (50 ms headless), whatever is on screen.
- What misled us: it looks like a slow interpreter. The trace shows 168,000 calls to `sceKernelGetSystemTime` in 420 frames.
- Root cause: the host stops guest time at the end of each frame, so a loop that waits for a later time cannot end in that frame.
- Fix: after 8 questions less than 50 us apart, the call also sleeps 100 us. Idle guest time is skipped, not waited for.
- Verified by: in menus, frames went from about 32 ms to 6-9 ms, software graphics included.

### "There is no Memory Stick inserted" [Reusable]
- Root cause: `sceIoDevctl` returned success without writing the answer. The game asks `mscmhc0:` for `0x02025801` and wants 4.
- Verified by: the save dialog opens; `tests/test_smart_bomb.cpp`.

### An asynchronous read must be reported as finished only once [Important] [Reusable]
- Symptom: the game stopped about 30 seconds into a new game, with a bad pointer (`0x01EF0151`) in the thread that plays music.
- What misled us: the place of the crash is a callback at the end of a track, far from the cause.
- Root cause: `sceIoPollAsync` returned 0 with no read in progress. For the game 0 means "new data has arrived", so it handed the same block to the decoder before every frame of music, and the track ended much too early, when its owner was already gone.
- Fix: `call_system` in `src/game/` remembers which reads were started, and otherwise answers `0x8002032A` (no asynchronous operation).
- Verified by: 2,900 frames through the menus and the introduction of a new game, twice; `tests/test_smart_bomb.cpp`. The link between the early end and the bad pointer is read from the code, not traced.

<!--
### Short title [Important] [Reusable]
- Symptom:
- What misled us:
- Root cause:
- Fix:
- Verified by:
-->

### Is the interpreter fast enough in a browser? Probably, without much room [Important]
Measured on 2026-12-24 on one Windows PC, WebAssembly in Node 26, one run each, from boot to the introduction of a new game. Milliseconds for each 1/60 s, budget 16.7. "CPU" is everything except graphics, which here are drawn in software and in a browser would go to WebGL.

| Scene | CPU, native | CPU, WebAssembly |
| --- | --- | --- |
| Loading screens | 2 to 7 | 3 to 12 |
| Title and 3D menus | 8 to 13 | 8 to 14 |

- The two builds are close, and repeated runs differ by several milliseconds: read these as orders of magnitude.
- PSP-V-JIT made it **slower** here: 20 to 72 ms in total against 10 to 24 without it on the same scenes, with 3,294 blocks rejected and 23.6 million returns to the interpreter. Replaced in WebAssembly by `src/jit/`, below.
- Later measures, with a real level and in a browser, are in the next section and under "Speed and frame rate". A phone is still not measured.
- The first WebAssembly numbers showed no graphics time at all: `Ge::stats().nanoseconds` is not filled there. `GeWorker::busy_ms()` works everywhere.

### Translating the game to WebAssembly while it runs [Important]
In the browser the first bomb needed 20 ms of processor for each 1/60 s and ran at 78% speed; 90% of that was the interpreter. `src/jit/` brings it to 8-13 ms and full speed on the same machine. No generated code is published: the page makes it from the player's own disc.

- **Reusable. Translate whole functions, not basic blocks.** PSP-V-JIT makes one WebAssembly module per block, so every jump leaves WebAssembly, goes through a dispatcher and comes back: slower than the interpreter. Here everything reachable from a hot address without calls becomes one function: a `loop` with a `br_table`, forward jumps as direct branches.
- **Reusable.** Put the new functions in the program's own `wasmTable` (`-sALLOW_TABLE_GROWTH=1`): C++ then calls them as ordinary function pointers, without passing through JavaScript.
- **Reusable.** Compile with the asynchronous `WebAssembly.instantiate` and keep interpreting until it is ready: no pauses. Many regions in one module, handed over once per frame.
- **Reusable.** Instructions that are rare or hard call the interpreter for that one instruction (`patches/0003`). The translator can stay small and still refuse nothing. Counting those calls says what to translate next.
- **Reusable.** VFPU prefixes are known while translating, so they cost nothing at run time. The hard cases are the ones around delay slots: a prefix that waits across a branch, and an instruction in the slot that does not consume it.
- **Reusable.** Test with random programs against the interpreter, and let the test remove instructions from a failing program until only the needed ones are left: it turned 30 lines of noise into 4 that named the bug. Beware of the reference too: the interpreter caches decoded blocks and checks only their first and last word, so a test that reuses addresses must make it forget them.
- **Reusable.** A large `thread_local` array with a non-zero initial value is stored whole in a threaded WebAssembly file and copied for each thread: 19 of the 20 MB of the first build. Allocate it at first use (`patches/0004`): 2.2 MB, 0.4 compressed.
- Tried and dropped: regions that continue straight in each other with WebAssembly tail calls. The passages through C++ fell from 182 to 3 million, the time did not change (3.9 ms either way). Count time, not calls.
- Measured in Node, where nothing else uses the processor: the first bomb needs about 4 ms for each 1/60 s at 30 pictures a second and 4.7 at 60. The interpreter compiled for Windows needs about 10 at 30.
- What may differ: the sign and payload of a not-a-number. One random program in about 300,000 shows it, by reading one as an integer.

### The same translator on ARM64 [Important]
`src/jit/arm64_compiler.cpp` turns the WebAssembly functions of `src/jit/region_translator.cpp` into ARM64 code, for Android, Linux and macOS on ARM. Only one translator knows the PSP, so every fix and every test counts for both. No speed measured on a real phone yet.

- **Reusable.** Checked without any ARM computer: the Unicorn emulator, loaded only by the tests, runs the generated code on x86. 50 rounds of random programs gave the interpreter's results, except for the sign of some not-a-numbers, where x86 and ARM themselves differ. The real game reached the first bomb after thousands of frames with the same pictures, byte for byte.
- **Reusable.** Plant a bug on purpose now and then: a comparison that finds nothing proves something only if it can find something. Two planted bugs were both found.
- **Reusable.** Unicorn crashes inside itself after some hundred thousand calls into changing code. Emptying its translation cache every 50,000 calls (`UC_CTL_TB_FLUSH`) avoids it.
- **Reusable.** C++ exceptions cannot cross generated code, which has no unwind tables. Helpers called by it keep the exception aside, and it is thrown again after the generated code has returned.
- **Reusable.** On ARM64 compilers join `a * b + c` into one instruction with one rounding, and the interpreter then differs from the PSP, from x86 and from the translated code in the last bit (or gives infinity instead of not-a-number). `-ffp-contract=off` for everything. Unicorn on x86 could not show it, because there the interpreter is x86 code: only the Mac of the CI did. 110 such instructions in the interpreter before, none after.
- The comparison also found a mistake of the web version: saturation to 0..1 lost the sign of -0.

### A translator that silently stops translating [Important] [Reusable]
- Symptom: excellent speed on a phone, but 4 to 5 seconds of black when a puzzle loads.
- Cause: the memory for ARM64 code (32 MB) was full after about 4,100 regions. From then on every new piece of code was refused, marked as "do not try again" and interpreted for ever. A frame that loads a level ran millions of blocks that way.
- Two things filled it. The blocks of a loop become hot together and all wait in the queue: each got a region of its own, a copy of the same code. And nothing was ever thrown away.
- Fix: skip an address that meanwhile became part of another region; when the memory is full, throw everything away and start again, never while translated code is waiting for a system call to return; and translate during a long frame too, one region every 2,048 interpreted blocks, instead of only between frames.
- Also: a division by zero check is a likely branch with `break` in its delay slot. The translator refused it, so every 64-bit division left the translated code. Now only the taken branch leaves.
- Measured in Unicorn with the real game: blocks interpreted in the worst loading frame at boot from 5,021,055 to 34,197; at the start of Detonator Lasers from 3,443,277 to 47,871. The seconds on the phone are for the owner to confirm.
- Count what falls back to the interpreter, per frame, and look at it after a long run: a test that starts from zero cannot see a table that fills up. `--jit-background 1` of the headless runner translates as the app does.

### A black screen that was not slowness [Important] [Reusable]
- Symptom: seconds of black before a bomb, still there on the phone after the translator was corrected (entry above). That fault was real, but not the only cause.
- What told them apart: for each frame, its time and whether the picture is black. 245 vblanks of black in a row, on the fast computer too, with the game drawing its 30 pictures a second and little work: it was waiting, not computing.
- Cause: the game loads each bank of sounds with a state machine (`0x08874DBC`, state at `+0x120`) that takes one step per picture: open, measure, read, close, and a wait after each. 20 vblanks for a file of 10 to 60 KB, a dozen files in a row. A fast disc changes nothing.
- Fix: both calls go through a loop that repeats the step until the state stops changing, ends or fails. Before Bomb 10: from 245 to 69 vblanks, 4.1 to 1.2 seconds. Each read still puts its thread to sleep, so the music thread keeps its time to finish.
- To find such a thing, log the file calls with the frame number and the return addresses found on the stack. Equal distances between them mean a step per picture.

### Android on a computer without virtualization
- **Reusable.** This computer is itself a virtual machine, and the Android emulator normally refuses to start there. It does work, slowly, with software emulation (`ANDROID_I_WANT_MY_TCG=yes`, `-accel off`), under three conditions: emulator **32.1.15** instead of 37.3.10, which crashes as soon as the processor starts; `-qemu -cpu android64,-pclmulqdq,-aes`, or the kernel stops on an instruction that is announced but not emulated; `-feature -HostComposition,-Vulkan` and the start animation left on, or the image's composer crashes again and again. Android 10 x86_64 then starts in two minutes.
- **Reusable.** It proves that things work, not how fast: a frame takes a good part of a second.

### Graphics and drivers
- **Reusable.** Remote desktops and virtual machines on Windows offer only OpenGL 1.1, and context creation may succeed anyway: check for a modern function (`glGenVertexArrays`) before trusting it. Fallback order here: OpenGL 3.3, OpenGL ES 3 through ANGLE, software drawing.
- **Reusable.** ANGLE from Chromium does not export the standard `egl*` functions, so SDL cannot use it; Firefox's does. It runs on Direct3D's software device, which lets a machine without a GPU test the GPU renderer.
- **Reusable.** OpenGL ES refuses `glReadPixels` with `GL_RGB` and leaves the buffer untouched: black screenshots, correct picture. Read `GL_RGBA`.
- **Reusable.** A software rasterizer needs the top-left rule, with whole-number edges. Without it, the pixels on the diagonal of a translucent rectangle are blended twice and a line appears (`patches/0007`).
- **Reusable.** Software drawing can use every processor without changing one pixel: queue the triangles, then let each thread draw a horizontal band, going through the whole queue in order. Draw the queue before anything reads or rewrites its memory: copies, textures that are drawings, a new target, the end of the list. On 6 processors: 10.2 to 4 ms. Two runs of a game may differ by themselves, so check it inside one run: draw every queue both ways and compare the video memory (6,000 queues, no difference). `patches/0008`.
- **Reusable.** Metal that looks like fine grain or static is a reflection texture repeated too often. In texture mapping mode 2 the PSP takes each coordinate from the angle between the surface and one of two lights (command `0xC1` says which), `(1 + cos) / 2`. The world matrix may scale the normal, so normalize it: here models are 655 times larger. `patches/0009`.

### Speed and frame rate
- **Reusable.** In a browser WebGL calls return at once and are drawn later in another process, so timing them says nothing. A slow graphics card shows only as a longer pause between two `requestAnimationFrame` calls.
- **Reusable.** Without a graphics card a browser emulates it on the processor: Chrome took 3.6 of the 6 cores of the development machine, and the same work of the page went from 4 to 8-19 ms, changing from one hour to the next. Compare variants alternately in the same session, several times, and measure the processor alone in Node.
- **Reusable.** A thread that draws on an OffscreenCanvas must return to the browser after each picture. Coming back with `setTimeout(0)` costs 4 ms, the browsers' minimum for repeated timers; a `MessageChannel` costs nothing (`patches/0005`). The gain here was small but showed in three comparisons out of three.
- **Reusable.** An automatic frame rate must look at the pictures really shown, not only at the time the work took: 45 uneven pictures a second passed every check on time and looked worse than 30.
- **Reusable.** With a 60 Hz monitor and a 59.94 Hz game, a plain "has 16.68 ms passed?" gives zero and two steps by turns because of jitter. Allow the first step half a frame early and the second only half a frame late.
- **Reusable.** Before optimising for 60 FPS, look for the game's own frame rate variable: follow the callers of its clock function up to the main loop. An engine with a fixed step often computes it from one global.

### Sound and disc timing
- **Reusable.** `SDL_GetAudioStreamQueued` hardly ever returns 0, even when the sound is interrupted all the time. Count a gap below about 2 ms. Use `SDL_AUDIO_DRIVER=dummy` to test timing on a machine without a sound card.
- **Reusable.** Before trusting "no sound gaps", check that a sound device was open. A computer without one also reports zero.
- **Reusable.** Sound gaps only at scene changes: the time limit of a frame was checked every 1024 calls of the interpreter, but one call can last a millisecond when a scene loads, so a frame allowed 40 ms took up to 340 and the sound thread waited. Look at the clock after every call (it costs nothing measurable) and allow the game less than a vblank, 14 ms: loading continues in the next frame. From 8 gaps to none in 5,000 frames. The automatic frame rate must then count a frame that used all its time as late, because no frame looks long any more.
- **Reusable.** Instant file reads break games that free memory while a thread of theirs is still finishing: the disc's slowness was the protection. Symptom: a crash on overwritten objects right after a scene change, always in a sound thread. Let each synchronous read put its thread to sleep for a time proportional to its size; 8 MB/s is enough here and still much faster than a UMD.
- **Reusable.** Crackling is not always a gap. Music and effects are added in 32 bits and cut to 16 at the end: in Deflector up to some 550 samples a second were cut, with no gap at all. Count the samples at the limit (`cut=` in the report of `bomb2k5_headless`). A limiter lowers the volume before the peak and raises it slowly after (`patches/0014`). Down in 64 samples still flattened the tops of the waves; 1024 does not: on two runs otherwise identical, Deflector went from about 250 cut samples a second to 2. Part of the cut is in the game's own music, and stays.

### Changing the game's menus
- **Reusable.** To add an entry to a game's menu, look for its list in memory before drawing anything: copying an entry gets its font, colours, movement and sounds for free. Copy the state of the fade as a whole group, or the copies stay invisible.

### Touching a game made for buttons
- **Reusable.** Do not keep a table of places on the picture: boards grow and cameras move. Read the camera and the pieces from the game's memory at every touch, project them, take the nearest piece. The same code then covered boards of 15, 45 and 65 tiles.
- **Reusable.** To find the camera in memory, look for a position and a unit quaternion that project two or three known pieces onto the pixels where the picture shows them. The opening angle follows from the same equations.
- **Reusable.** An automatic player that wanders at random proves only what it finishes: two bombs looked blocked for hours. Keeping the game open, sending a few moves and looking at a picture after each one showed the rule in ten minutes.
- **Reusable.** Let the buttons do the work. Writing the cursor's number turned the right tile but left the light on the old one. Writing a neighbour's number and pressing one direction moves light, sound and rules together.
- **Reusable.** Something heavy that follows a finger overshoots. Count the way it needs to stop (speed squared times a constant measured once) as already done.
- Here `a0` of the update function points `0x20` before the object whose class table identifies the puzzle; every offset is in `direct_touch.cpp`.
- When a new button is pressed right after another, the game must first see both released. A direction held from leaving a detector swallowed the step that followed, and the cell beside was marked.
- The game's own tutorial texts say which buttons each puzzle uses: in memory they are plain text, with `{`, `]`, `[`, `}` for Cross, Circle, Square, Triangle.
- The tables of functions of the nineteen minigame classes stand in a row, `0x158` bytes apart, in the order of `src/game/minigames.hpp`.
- **Reusable.** A piece that turns before it moves keeps its old direction in memory until the turn ends. Maze Chase chose, between two ways equally long, the one straight ahead; with the old direction that was the other way at every look, and the robot turned for ever on the spot. Count the turn in progress too (`ahead` in `src/game/board_touch.cpp`).
- **Reusable.** Try a touch command from the state in which the game opens, not only after the steps that the tester knows. The crank of Pulleys has its arrows from the start but is not in hand yet: every test had tapped it first, and the owner, who saw the arrows, put a finger anywhere and nothing moved.
- **Reusable.** A number in memory that fits on one board may fit by chance. The "number of gears" of Pulleys was right on the first board and wrong on the others, so the gears with a belt, at the end of the list, did not exist for the finger. Compare such a field with the length of the list on several boards, and what can be touched with what the arrows reach (four boards, up to 29 gears).
- **Reusable.** To hide the buttons until the first menu, one look at the game's state is not enough: between two movies a menu exists for about 5 vblanks. Believe it after 30.

### Repeatable runs and tests
- **Reusable.** To find who uses a function of the game, register a host function at its address: the interpreter and the translated code both stop there. It reads the return addresses on the stack, repeats the one or two instructions it covers and jumps past them. This led from the random generator to the scripts of the bombs. Log only the calls that matter: with all of them the game became too slow to test.
- **Reusable.** Fixing the seed at start is not enough for a repeatable game when effects use the same generator: the result depends on how long the menus stayed open. Give the game's logic its own generator, chosen by the address of the caller, and restart it when a level begins.
- **Reusable.** An emulated game becomes repeatable to the last byte when four things stop depending on the computer: the clock (count the interpreter's work instead), the length of a time slice, the graphics thread (wait for it after each list) and the date. It took about 70 lines, and comparing the whole memory of two runs is a complete test. `patches/0010`.
- **Reusable.** With a repeatable game, keep one instance open and send it commands from a file: minutes of navigation are paid once, not at every attempt.
- **Reusable.** Repeatable runs also compare two renderers on the very same frame, software against OpenGL. A lamp that was white in one picture and turquoise in the other turned out to blink: the same in both.
- **Reusable.** Test scripts should read from the game's memory which menu is open. Fixed waits went to the wrong menu as soon as a movie took longer.

- **Reusable.** To try a whole game quickly, decode the save first. A save with everything open, signed again, opened all 35 levels in about half an hour, several at a time, and the game accepting it proves that the format is understood.
- **Reusable.** Do not name fields by their order. The list of names next to the code (`unlocked_story_02`) had the right order and the wrong names; only the hash showed that they are `_STORY02`.

### Storage shared by all the sites of one owner [Important] [Reusable]
- `owner.github.io/a/` and `owner.github.io/b/` are one origin: same localStorage, databases, private files, caches and limit. One `localStorage.clear()` in a project deletes the settings of all of them. A test that reads the scripts and accepts only known names costs little.
- An IDBFS mount has its path as the name of the database: `/ms0` or `/saves` collides with the next Emscripten project.
- `navigator.storage.persist()` stops only the browser's own cleaning. Edge refuses it in silence on a new profile; Firefox asks the player, and the promise waits as long as they do: never await it before starting something.
- Firefox brings back the ticks of checkboxes after a reload. A box that must begin empty needs `autocomplete="off"`.
- To test the answers: in Firefox the preferences `dom.storageManager.prompt.testing` and `dom.storageManager.prompt.testing.allow`; in Chromium `Browser.grantPermissions` with `durableStorage`, after which `persisted()` is already true.

### Tools
- **Reusable.** On Windows, `git diff` with `core.autocrlf=false` on a CRLF checkout marks every file as changed. When generating patches keep the user's setting.

### Movies (PMF)
hell2k handed each packet of the file to the decoder and emptied the ring buffer at once; no movie could play. `patches/0006` fixes both, for the browser (WebCodecs) and for any host that offers a `MovieDecoder`; on Windows it is the system's own, through Media Foundation.

- **Reusable.** A decoder wants whole pictures. One picture spans several packets; each begins with an access unit delimiter (NAL type 9).
- **Reusable.** Release packets from the ring buffer only when all they hold has been returned to the game. Players poll `sceMpegRingbufferAvailableSize` and take an empty buffer for the end of the movie.
- **Reusable.** Decode about 8 pictures ahead: WebCodecs answers later, never within the same call.
- **Reusable.** These movies declare the full range of colours (0 to 255) in their H.264 header. With the usual 16 to 235 conversion the whites burn. Compare one pixel with a browser.
- **Reusable.** Android: never accept only the colour formats 19 and 21 from MediaCodec. A real phone may answer "flexible" (`0x7F420888`) or a number of its maker, while the emulator says 19 and hides the mistake. `image-data` in the format of each output buffer (`AMediaCodec_getBufferFormat`) says where the three planes are, whatever the name (`src/app/movie_layout.hpp`).
- **Reusable.** A silent fallback hides faults: skipped movies looked like a feature, and the buttons that flashed between them like another problem. Say on the screen why something was skipped.
- **Reusable.** The Chromium that Playwright downloads has no H.264. Test movies with `channel: "msedge"`.
- **Reusable.** The "N" editions of Windows lack Media Foundation: load `mfplat.dll` by hand, or the program does not start there.

## Decisions

Date, decision, reason. Include deliberate differences from the usual method.

- 2026-12-24: static recompilation family, but interpreter first; no AOT unless measurements ask for it.
- 2026-12-24: the measurements asked for more only in the browser, so the web build translates the game while it runs (`src/jit/`, our own, MIT) and Windows keeps the interpreter. AOT is still not used: code generated from the game could not be published.
- 2026-12-24: the owner wants the JIT on web and Android, and finds one for Windows excessive: the interpreter is fast enough there.
- 2026-12-24: hell2k is a submodule used as a library, instead of a copy of its host. Copies drift apart; a separate shared repository would have meant changing hell2k before seeing anything run.
- 2026-12-24: Windows first, then Web. No online feature for now. The public title was `bdu2005`, then `bdu2k5`.
- 2026-12-25: the project is called `bomb2k5`. The owner found `bdu2k5`, from the game's BDU Headquarters, too obscure. Changed before the first release, because the Android application id, now `org.bomb2k5.app`, cannot change after it.
- 2026-12-24: the web page takes its user experience from hell2k's portal specification, and only the theme is ours. **Reusable:** the first themes, built on ideas ("a red case", "a warning label"), were all rejected; the one that worked takes its colours from the screens of the game itself, and joins two of them.
- 2026-12-24: Memory Card Sync uses hell2k's script and server through a small configuration object, instead of a copy. The relay is published by the owner; without its address the page hides the feature.
- 2026-12-24: **Reusable:** Android screens can be looked at without a device or an emulator. Robolectric 4.16 with `GraphicsMode.NATIVE` draws an activity to a PNG on a plain JVM in about a minute and a half, even on a computer without virtualization. The same way hell2k's Java sync engine was tried against a browser, through the local relay. It was a project of its own outside the repository: not a dependency.
- 2026-12-24: no more tests in the Android emulator: without virtualization the title alone takes four minutes. The owner tests on real phones. Touch is tested on Windows, with the same SDL events.

- 2026-12-25: the server for Memory Card Sync left this repository. relay-save-now serves all the owner's projects, each under its own address, and here there is only that address. **Reusable:** write it in one file that the page, CMake and Gradle all read, with a test that looks for a second copy: two versions with different addresses both work, and never find each other.
- 2026-12-25: a save received while the game runs is written to disk, and the program starts again. The game keeps its save in memory, and the next time it saves it would put the old one back.
- 2026-12-25: **Reusable:** keep a screen that depends on the network apart from the network: one class with states in and actions out, tried with a pretended device in milliseconds. The real service then needs only a few trials, two devices in each direction, comparing files byte by byte.

- 2026-12-25: the owner tries the page from other devices with `run dev-lan`, as in hell2k: Vite over HTTPS with a certificate made on the spot. **Reusable:** `tailscale serve` also gives HTTPS, but must first be enabled in the account; this works at once on every Tailscale name and address. Vite answers the files of the built site untouched, so what is tried is what gets published.

## Confirmed facts

Edition, hashes, entry point, memory map. Move them to their own document when they grow. Mark anything unverified as a hypothesis.

- Disc: *Smart Bomb* (USA), `ULUS-10016`, 119,406,592 bytes, SHA-1 `7e48741e1ba9f058af09448f08b265130e2f5878`, SHA-256 `0e4a38bb53244bd45a3e2e34a4dcee2d13e2404b027dc2949d6b56ece924bc8a`.
- `BOOT.BIN` is a plain, relocatable PRX (`e_type` `0xFFA0`), module `Bomb`, 56,246 relocations, no symbols. Loaded at `0x08804000`-`0x089DF568`, entry `0x0885F59C`.
- 184 imports. 162 have their NID in hell2k's host at `497445a`; that says they are present, not that they are right.
- Game data: `GLOBAL.PSP` and `USA.PSP`, both starting with `01 00 00 10 "CLU" 00`. Format not studied. No sign of code overlays so far.
- The game draws at 30 FPS and waits by calling `sceKernelGetSystemTime` in a loop.
- Modules of the bomb are "BSComponentObject"s. `0x0881FABC` updates the one on screen, `0x0881B450` completes it (seven callers); both get the object in `a0`, its state is at `+16592`. `src/game/cheats.cpp` uses them.
- Bombs 8 and 9 are 3 x 3 modules with the detonator below the middle one. A module that says LOCKED opens when one beside it is defused; the detonator opens last. Some hide a bonus game. A request to defuse waits in memory until a module opens, so `skip-module` right after Cross always works.
- Modes: 10 story bombs, 4 arcade levels, 10 challenges, 11 special puzzles. What was tried is in `COMPATIBILITY.md`, the save in `SAVEDATA.md`.
- Names become numbers with one hash, in lower case: `h = h * 0x183 + character`, from 0, 32 bits. Menus, texts and values of the save use it.
- The program still has the names of its C++ classes. The name leads to the description of the class, that to its table of functions, and the objects of that class begin with the address of the table: this counts the puzzles of a bomb (`BSMirrorGameObject`, `BSBallGameObject`...) in a picture of the memory. In `BSBombObject` the countdown is at `+0xD78`, in milliseconds.
- Menus are compiled scripts (`SCRT`) that call functions by hash of their name (`menu_add_component`, `menu_set_component_text`...), all through the dispatcher at `0x088C2190`. The open menu is a plain list in memory: name of the menu, up to 40 entries of `0x1B8` bytes, selected entry. The object is found by its class, `0x089864D0`; the layout is in `src/game/game_state.hpp`. An entry has flags (`0x2`: not grey), an anchor for its place (1 left, 2 right, 4 top, 8 bottom, 0 centre) and the names of the entries above, below, left and right. While a menu fades in or out it ignores the buttons.
- What is on the screen: a table in the heap, after the words `41738A68 773BBCDE 783359B2`, has a place for the first object of each class. `+0x48` is the bomb seen from outside, `+0xAC` a scene drawn by the game, which Start skips. The movies at the start are files, not scenes: Start or Cross skips them too (title at frame 690 instead of 1560), and calls to `sceMpegAvcDecode` tell that one is playing.
- Detonator Rods: the rods are at `+0x1230`, `0x1C` bytes each, with how far they are out (-4.5 to 0) and their state (0 out, 1 good, 2 red); `+0x14E4` counts them and `+0x14E8` is the one in front. During a pull the game uses a camera other than the one at `+0x580`.
- Texts are found by hash in five tables (`0x08982E74`), and the game fills only one. A table of ours in the last place gives new texts without touching the game's.
- The names of the menus mislead: `gameopt_menu` is the one with SINGLE PLAYER and OPTIONS.
- The program knows that the player is in the menus because their music plays (`src/game/debug_mode.cpp`).
- Frame rate: `0x0897E000` holds 30, and `0x088817A0` returns the step, 3000 / rate, in ticks of 1/3000 s. The scheduler is `0x08880CA4`, with its four timers at `0x089B3540`. At 60 the countdown of a bomb runs about 3% slow (whole milliseconds are lost at every step; at 30 about 1%).
- Random numbers: puzzles and menu effects use one Mersenne Twister (`0x0886ECB8`, seeded from the date at `0x0886EC94`) through three helpers at `0x0886C460` to `0x0886C524`. Menus draw from it at every frame. Bombs are scripts whose commands are at `0x08819000` to `0x08819A00` (`bomb_set_story_mode`, `bomb_select_random_component`, `bomb_create_component`...); in Bomb 1 all the choices are made while the bomb loads. A second, simple generator at `0x0893C7B4` serves a middleware.
- After a direction that moves a cursor, the game ignores other directions and Cross for about 18 vblanks: its key repeat holds back all the buttons together. Code that presses buttons must look in memory whether they were heard, and insist, not count vblanks.
- `0x0881F5A0` (result, puzzle, position, direction) answers which piece lies in a direction, with its name, for Train, Mirrors and Balls. A piece has its position at `+0x30`, and at `+0x14D0` a node with the name (`+0x104`) and a byte that is 0 while an animation runs (`+0x4AD`). It leaves out the pieces whose node has 0 at `+0x4AC`, and those hidden: 0 at `+0x80` of the piece itself or of what it hangs from (`+0x70`). The same `+0x80` in the node means nothing: reading it there made a tap skip some balls.
- What is particular to each puzzle begins at `+0x1230`; the offsets below count from there. Mirrors: selected `0`, taken `4`, then `0x34` bytes each from `8` (kind 0 fixed, 1 square base, 2 round base; pointer, column, row, turn), count `0x348`, lasers `0xFDC`, cells `0x1044` (15 x 7 words, 0 and 6 free). Maze Chase: cells `0` (15 x 11 bytes, 0 free), the player `0xA8`. Robot: moving `4`, cards `0x14`, taken `0x8C`, selected `0x94` (-1 is PLAY). Train: count `4`, selected `8`, junctions from `0xC`, `0x14` each. Balls: camera `0`, balls from `0x30`, `0x20` each, selected `0xE4`, taken `0xE8`. Follow Sequence: lamps from `0`, 8 bytes each, count `0x40`.
- Pulleys, from the same place: number of gears `0x5A4` (`0x18` is something else, and equal to it on some boards), up to 29 seen, those with a belt after the others; gears from `0xA4`, `0x28` bytes each (pointer, column `+4`, row `+8`, angle `+0xC`, partner of the belt `+0x10`, byte `+0x14` 1 if it can move); selected `0x5BC`, taken `0x5C0`; board from `0x5CC`, 15 x 7 words, 0 is free. Gear 0 had the crank in the five boards looked at. Selected (round arrows) is not taken (arrows in a cross): the crank turns only when it is taken, after Cross.
- Frame rate, the automatic choice: a puzzle always stumbles while it loads and its code is translated for the first time. Counting that as "this device cannot do 60" kept a fast phone at 30 for 40 seconds or more, until a pause gave it time. What happens in the first ten seconds after a change of place must not weigh on later: 60 is tried again after two seconds.
- Android: a view that refuses a touch (`onTouchEvent` returns false on `ACTION_DOWN`) sees neither its movements nor its end. To know how long a finger stays on what is below, look at the events in the activity's `dispatchTouchEvent`.
- **Reusable.** Code that presses a button until the game answers needs a sign that is about the rules, not about the picture. Train looked at the animation of the junction, which at 60 pictures a second was never seen running: one tap switched it six times, and the test at 30 had passed. Now it looks at the cell of the board that the junction changes. Test such code at both rates.
- Matching Pairs, from `+0x1230`: the card under the cursor `0`, cards from `4` (`0x18` bytes each), count `0x304`, the one face up `0x630` (-1 none). Moving Cups: cups from `0` (`0xC` each), count `0xC0`, cursor column `0xC4` and row `0xC8`, `0x160` is 1 while the player may choose, `0x164` counts the mistakes. Train: the board is at `0x6E0`, 13 words for each row; a junction has its column at `+8` and its row at `+0xC`.
- SELECT PROFILE is the menu `0xF647CF26`. It does not listen for a moment after it has appeared, without any sign of it in its entries. The names of the profiles are at `+0x5C` of the object at `0x0897EA8C`, `0x100` bytes each.
- **Reusable.** Web: a C++ exception that leaves the function of `emscripten_set_main_loop`, or a trap of WebAssembly, ends the loop without a word: the picture stands still and nothing answers to touch or keys. The loop now catches exceptions, and the page listens to `error` for `WebAssembly.RuntimeError`; both show the reason.
- **Reusable.** Web: the browser may suspend an `AudioContext` on its own, and `suspend()` finishes later, also after a `resume()` when a page is hidden and shown quickly. `onstatechange` is the place to start it again, and once more at the next touch or key, because without a gesture the browser may refuse.
- The memory of the page is not short: 320 MB, of which 224 MB were still free after four levels, and the whole disc, which stays in memory once read, is 114 MB. Do not look there for a crash.
- In Node, `--jit-background 1` runs no translated code: compiled modules are handed over only when the program returns, and then the program crashes in `regionjit_ready`. That crash is of the test, not of the game.
