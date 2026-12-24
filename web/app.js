// The page around the game: the player's disc image, input, sound and saves.
"use strict";

const $ = (id) => document.getElementById(id);
const query = new URLSearchParams(location.search);
const DISC_ID = "ULUS-10016";
const SAVES = "/bdu2k5/ms0";                   // also the name of the browser's database: sites of one owner share storage
const DEBUG_SAVES = "/bdu2k5/ms0_debug";
const ISO_COPY = "bdu2k5-disc.iso";
const SETTINGS = "bdu2k5-settings";
const testing = query.has("test");

let settings = {};
try { settings = JSON.parse(localStorage.getItem(SETTINGS)) || {}; } catch { /* storage is off: use the defaults */ }
function remember(key, value) {
  settings[key] = value;
  try { localStorage.setItem(SETTINGS, JSON.stringify(settings)); } catch { /* the same */ }
}

function show(text, wrong = false) {
  $("message").textContent = text;
  $("message").classList.toggle("wrong", wrong);
}

// ---- the disc image ---------------------------------------------------------------------------

const SECTOR = 2048;
let chosen = null;      // File
let fromCopy = false;

/** WebKit sometimes refuses to read a part of a file (NotFoundError) and accepts the same request a moment later. */
async function read(file, start, end) {
  for (let left = 8; ; --left) {
    try {
      return await file.slice(start, end).arrayBuffer();
    } catch (e) {
      if (left === 0) throw e;
      await new Promise((done) => setTimeout(done, 10));
    }
  }
}
const slice = async (file, start, length) => new Uint8Array(await read(file, start, start + length));

/** Reads the folders of an ISO 9660 image: path in lower case -> {path, start, size, folder}. */
async function readDisc(file) {
  const volume = await slice(file, 16 * SECTOR, SECTOR);
  if (String.fromCharCode(...volume.subarray(1, 6)) !== "CD001") throw new Error("This is not a disc image (.iso).");
  const u32 = (bytes, at) => new DataView(bytes.buffer, bytes.byteOffset).getUint32(at, true);
  const files = new Map();
  const folders = [{ prefix: "", start: u32(volume, 158) * SECTOR, size: u32(volume, 166) }];
  while (folders.length > 0) {
    const { prefix, start, size } = folders.pop();
    if (files.size > 20000 || size > 1 << 22) throw new Error("This disc image is damaged.");
    const data = await slice(file, start, size);
    for (let at = 0; at < data.length;) {
      const length = data[at];
      if (length === 0) { at = (Math.floor(at / SECTOR) + 1) * SECTOR; continue; }  // records do not cross sectors
      const nameLength = data[at + 32];
      const name = String.fromCharCode(...data.subarray(at + 33, at + 33 + nameLength)).split(";")[0];
      if (nameLength > 1 || data[at + 33] > 1) {  // names 0 and 1 are "." and ".."
        const entry = { path: prefix + name, start: u32(data, at + 2) * SECTOR, size: u32(data, at + 10), folder: (data[at + 25] & 2) !== 0 };
        files.set(entry.path.toLowerCase(), entry);
        if (entry.folder) folders.push({ prefix: entry.path + "/", start: entry.start, size: entry.size });
      }
      at += length;
    }
  }
  return files;
}

async function mountDisc(file) {
  const files = await readDisc(file);
  const id = files.get("umd_data.bin");
  const program = files.get("psp_game/sysdir/boot.bin");
  const found = id ? String.fromCharCode(...await slice(file, id.start, 10)) : "";
  if (found !== DISC_ID) throw new Error(`This is ${found || "another disc"}. bdu2k5 needs Smart Bomb, USA edition (${DISC_ID}).`);
  if (!program) throw new Error("The disc image has no BOOT.BIN.");
  FS.mkdirTree("/disc/PSP_GAME/SYSDIR");
  FS.writeFile("/disc/PSP_GAME/SYSDIR/BOOT.BIN", await slice(file, program.start, program.size));
  FS.writeFile("/disc.manifest", [...files.values()].map((e) => (e.folder ? `D ${e.path}` : `F ${e.size} ${e.path}`)).join("\n") + "\n");
  Module.pspIsoReadRange = async (url, first, last) => {  // called by the runtime for each piece it needs
    const entry = files.get(url.replace(/^disc\//, "").toLowerCase());
    return read(file, entry.start + first, entry.start + Math.min(last + 1, entry.size));
  };
}

const storage = () => navigator.storage?.getDirectory?.() ?? Promise.reject(new Error("no storage"));
async function keepCopy(file) {
  const handle = await (await storage()).getFileHandle(ISO_COPY, { create: true });
  await file.stream().pipeTo(await handle.createWritable());  // the old content stays until this ends
}
async function findCopy() {
  try {
    const file = await (await (await storage()).getFileHandle(ISO_COPY)).getFile();
    return file.size > 1 << 20 ? file : null;
  } catch { return null; }
}

function choose(file, copy = false) {
  if (!file || document.body.dataset.state !== "ready") return;
  chosen = file;
  fromCopy = copy;
  $("file-name").textContent = copy ? "Your copy is ready" : file.name;
  $("forget").hidden = !copy;
  $("remember").closest("label").hidden = copy;
  $("play").disabled = false;
  show("Press Play.");
}
$("file").addEventListener("change", (e) => choose(e.target.files[0]));
for (const type of ["dragenter", "dragover", "dragleave", "drop"]) {
  $("stage").addEventListener(type, (e) => {
    e.preventDefault();
    $("drop").classList.toggle("over", type === "dragover" || type === "dragenter");
    if (type === "drop") choose(e.dataTransfer.files[0]);
  });
}
$("forget").addEventListener("click", async () => {
  try { await (await storage()).removeEntry(ISO_COPY); } catch { /* already gone */ }
  chosen = null;
  $("file-name").textContent = "Choose or drop your ISO";
  $("forget").hidden = true;
  $("remember").closest("label").hidden = false;
  $("play").disabled = true;
  show("The copy was removed. Your saves are still here.");
});

// ?seed=1234 makes every bomb the same one.
function fixedSeed() {
  const text = query.get("seed") ?? "";
  return /^\d{1,10}$/.test(text) && Number(text) <= 0xFFFFFFFF ? Number(text) : -1;
}

$("play").addEventListener("click", async () => {
  startSound();  // browsers allow sound only after a click
  $("play").disabled = true;
  show("Starting...");
  try {
    await mountDisc(chosen);
  } catch (e) {
    show(e.message, true);
    $("play").disabled = false;
    return;
  }
  if (!fromCopy && $("remember").checked)
    keepCopy(chosen).catch((e) => console.warn("no copy of the disc kept:", e));
  document.body.dataset.state = "running";
  touchScreen = matchMedia("(pointer: coarse)").matches;
  showButtons(false);
  // Firefox slows down pictures drawn by a thread, so there the drawing stays on the page's own.
  const threads = query.has("threads") ? query.get("threads") !== "0" : !navigator.userAgent.includes("Firefox/");
  const offscreen = typeof OffscreenCanvas !== "undefined" && !!new OffscreenCanvas(1, 1).getContext("webgl2");
  const webgl = query.get("video") !== "software" && (offscreen || !!document.createElement("canvas").getContext("webgl2"));
  debugging = $("debug").checked;
  Module._bdu_rate(Number($("rate").value));
  applyScale();
  if (Module._bdu_start(webgl, threads && offscreen, debugging, $("jit").checked, fixedSeed())) $("canvas").focus({ preventScroll: true });
});

// ---- what the program tells the page ------------------------------------------------------------

const meter = { vblanks: 0, processor: 0, graphics: 0, worst: 0, flips: 0, from: 0 };
let software = null;

var Module = {
  canvas: $("canvas"),
  preRun: [() => {
    for (const folder of [SAVES, DEBUG_SAVES]) {
      FS.mkdirTree(folder);
      FS.mount(IDBFS, {}, folder);
    }
    addRunDependency("saves");
    FS.syncfs(true, (error) => {
      if (error) console.warn("saves: the browser's storage does not open", error);
      removeRunDependency("saves");
    });
  }],
  onAbort: (why) => Module.onGameStopped(String(why)),
  async onProgramReady(version) {
    $("version").textContent = `Version ${version}.`;
    const copy = await findCopy();
    document.body.dataset.state = "ready";
    show("You need your own copy of the game.");
    if (copy) choose(copy, true);
  },
  onGameStopped(why) {
    document.body.dataset.state = "stopped";
    $("panel-title").textContent = "The game stopped";
    $("setup").hidden = true;
    show(`${why} Reload the page to start again. Your saves are kept.`, true);
  },
  onVblank(processor, graphics, flips, rate) {
    meter.vblanks++;
    meter.processor += processor;
    meter.graphics += graphics;
    meter.worst = Math.max(meter.worst, processor, graphics);
    if (meter.vblanks < 60) return;
    const now = performance.now();
    const seconds = (now - meter.from) / 1000;
    const report = {
      speed: Math.round(meter.vblanks / seconds / 59.94 * 100), fps: Math.round((flips - meter.flips) / seconds), rate,
      processor: +(meter.processor / meter.vblanks).toFixed(1), graphics: +(meter.graphics / meter.vblanks).toFixed(1),
      worst: Math.round(meter.worst), gaps: sound.gaps, reserve: sound.reserve,
    };
    if (meter.from > 0) {
      $("readout").textContent = `${report.fps} FPS  ${report.speed}%`;
      if (testing) console.log("[meter] " + JSON.stringify(report));
    }
    Object.assign(meter, { vblanks: 0, processor: 0, graphics: 0, worst: 0, flips, from: now });
  },
  onBomb(seed) {
    $("seed").textContent = `Seed of this bomb: ${seed}`;
    if (testing) console.log(`[seed] ${seed}`);
  },
  onPicture(pixels) {
    software ??= $("canvas").getContext("2d");
    software.putImageData(new ImageData(new Uint8ClampedArray(pixels), 480, 272), 0, 0);
  },
  onSound(samples) {
    if (!sound.node || sound.context.state !== "running") return;
    const data = new Float32Array(samples.length);
    for (let i = 0; i < samples.length; i++) data[i] = samples[i] / 32768;
    sound.node.port.postMessage(data, [data.buffer]);
  },
  pspSavesChanged() {
    clearTimeout(Module.saving);
    Module.saving = setTimeout(storeSaves, 200);
  },
};
window.Module = Module;

// ---- sound --------------------------------------------------------------------------------------

const sound = { context: null, node: null, volume: null, gaps: 0, reserve: 0 };
async function startSound() {
  if (sound.context) { sound.context.resume(); return; }
  try {
    sound.context = new AudioContext({ latencyHint: "interactive" });
    await sound.context.audioWorklet.addModule("audio.js");
    sound.volume = new GainNode(sound.context, { gain: settings.muted ? 0 : 1 });
    sound.node = new AudioWorkletNode(sound.context, "game-sound", { outputChannelCount: [2] });
    sound.node.port.onmessage = ({ data }) => Object.assign(sound, data);
    sound.node.connect(sound.volume).connect(sound.context.destination);
  } catch (e) { console.warn("no sound:", e); }
}
function showMute() {
  $("mute").textContent = settings.muted ? "Sound off" : "Sound on";
  $("mute").setAttribute("aria-pressed", String(!!settings.muted));
}
$("mute").addEventListener("click", () => {
  remember("muted", !settings.muted);
  if (sound.volume) sound.volume.gain.value = settings.muted ? 0 : 1;
  showMute();
  $("canvas").focus({ preventScroll: true });
});
showMute();
document.addEventListener("visibilitychange", () => {
  if (document.hidden) sound.context?.suspend();
  else sound.context?.resume();
});

// ---- picture --------------------------------------------------------------------------------------

function applyScale() {
  const fixed = Number($("scale").value);
  const box = $("canvas").getBoundingClientRect();
  const fit = Math.ceil(Math.max(box.width / 480, box.height / 272) * devicePixelRatio - 0.05);
  const scale = fixed || Math.max(1, Math.min(4, fit));
  $("scale").options[0].textContent = `Fit the screen (${480 * Math.max(1, Math.min(4, fit))} x ${272 * Math.max(1, Math.min(4, fit))})`;
  Module._bdu_scale?.(scale);
}
function setting(id, apply) {
  if (settings[id] !== undefined) $(id).value = settings[id];
  if (query.has(id)) $(id).value = query.get(id);
  $(id).addEventListener("change", () => {
    remember(id, $(id).value);
    apply();
    $("canvas").focus({ preventScroll: true });
  });
}
/** The same for a checkbox. In the address, ?name=0 turns it off and ?name or ?name=1 on. */
function option(id, otherwise, apply) {
  $(id).checked = query.has(id) ? query.get(id) !== "0" : settings[id] ?? otherwise;
  $(id).addEventListener("change", () => {
    remember(id, $(id).checked);
    apply();
    $("canvas").focus({ preventScroll: true });
  });
  apply();
}
let debugging = false;  // the game is running in debug mode, which lasts until the page is reloaded
option("counter", false, () => { $("readout").hidden = !$("counter").checked; });
option("jit", true, () => Module._bdu_jit?.($("jit").checked));
option("debug", false, () => {
  const running = document.body.dataset.state === "running";
  if (running && $("debug").checked && !debugging) {
    debugging = true;
    Module._bdu_debug();
  }
  $("skip").hidden = $("seed").hidden = !(running ? debugging : $("debug").checked);
  $("debug-message").textContent = debugging && !$("debug").checked ? "Reload the page to leave debug mode." : "";
});
setting("scale", applyScale);
applyScale();
setting("rate", () => Module._bdu_rate?.(Number($("rate").value)));
new ResizeObserver(() => { if (document.body.dataset.state === "running") applyScale(); }).observe($("stage"));

function toggleFullScreen() {
  if (document.fullscreenElement) document.exitFullscreen();
  else $("stage").requestFullscreen?.().then(() => navigator.keyboard?.lock?.(["Escape"])).catch(() => {});
  $("canvas").focus({ preventScroll: true });
}
$("full").addEventListener("click", toggleFullScreen);

// ---- input ---------------------------------------------------------------------------------------

const KEYS = {
  ArrowUp: 0x10, ArrowRight: 0x20, ArrowDown: 0x40, ArrowLeft: 0x80, KeyZ: 0x4000, KeyX: 0x2000, KeyA: 0x8000,
  KeyS: 0x1000, KeyQ: 0x100, KeyW: 0x200, Enter: 0x8, Backspace: 0x1,
};
const STICK = { KeyI: [0, -1], KeyK: [0, 1], KeyJ: [-1, 0], KeyL: [1, 0] };
const GAMEPAD = [0x4000, 0x2000, 0x8000, 0x1000, 0x100, 0x200, 0, 0, 0x1, 0x8, 0, 0, 0x10, 0x40, 0x80, 0x20];
const held = new Set();
const touches = new Map();  // pointer -> button
let touchStick = [0, 0];
let touchScreen = false;
let taps = 0;  // on the picture, without using a button in between
const TAPS_TO_HIDE = 4;
let controls = null;  // config/controls.json
let minigame = null;  // the one whose buttons are shown
fetch("controls.json").then((r) => r.json()).then((c) => { controls = c; }, (e) => console.warn("controls.json:", e));
let finger = null;  // on the picture: { id, x, y } in pixels of 480x272, for the puzzles that can be touched

/** In the minigames played on the picture, some taps on it send the buttons away, except Start; the hand brings them back. */
function putAway(away) {
  taps = 0;
  $("touch").classList.toggle("away", away);
}
$("hand").addEventListener("click", () => putAway(false));

/** Real buttons hide those on the screen, until the next touch. */
function showButtons(physical) {
  $("touch").hidden = !touchScreen || physical;
  if (!$("touch").hidden) return;
  touches.clear();
  centreStick();
  for (const button of document.querySelectorAll("#touch .held")) button.classList.remove("held");
}
addEventListener("pointerdown", (e) => {
  if (e.pointerType !== "touch") return;
  if (e.target !== $("canvas")) taps = 0;
  else if ($("touch").hidden) putAway(false);
  else if (controls?.touch.includes(minigame) && ++taps >= TAPS_TO_HIDE) putAway(true);
  showButtons(false);
}, true);

/** Only the buttons that the minigame on the screen needs, so that the picture stays free. */
function chooseButtons() {
  if (!controls || $("touch").hidden) return;
  const now = Module.UTF8ToString(Module._bdu_minigame());
  if (now === minigame) return;
  minigame = now;
  if (!controls.touch.includes(now)) putAway(false);
  const shown = [...controls.always, ...(controls.minigames[now] ?? controls.menus)];
  for (const element of document.querySelectorAll("#touch [data-name]")) element.classList.toggle("unused", !shown.includes(element.dataset.name));
}

function onKey(event, down) {
  if (document.body.dataset.state !== "running" || event.ctrlKey || event.altKey || event.metaKey) return;
  if (/^(SELECT|INPUT|BUTTON|SUMMARY)$/.test(event.target.tagName)) return;
  if (down && !event.repeat && event.code === "F11") { event.preventDefault(); toggleFullScreen(); return; }
  if (down && !event.repeat && event.code === "F10" && debugging) { event.preventDefault(); Module._bdu_skip_module(); return; }
  if (!(event.code in KEYS) && !(event.code in STICK)) return;
  event.preventDefault();
  showButtons(true);
  if (down) held.add(event.code);
  else held.delete(event.code);
  sendInput();
}
addEventListener("keydown", (e) => onKey(e, true));
addEventListener("keyup", (e) => onKey(e, false));
addEventListener("blur", () => { held.clear(); touches.clear(); finger = null; });

function sendInput() {
  let buttons = 0;
  let [x, y] = touchStick;
  for (const code of held) {
    buttons |= KEYS[code] || 0;
    if (STICK[code]) { x += STICK[code][0]; y += STICK[code][1]; }
  }
  for (const button of touches.values()) buttons |= button;
  for (const pad of navigator.getGamepads?.() ?? []) {
    if (!pad || pad.mapping !== "standard") continue;
    const moved = Math.hypot(pad.axes[0], pad.axes[1]) > 0.15;
    if (!$("touch").hidden && (moved || pad.buttons.some((b) => b.pressed))) showButtons(true);
    pad.buttons.forEach((b, i) => { if (b.pressed) buttons |= GAMEPAD[i] || 0; });
    if (moved) { x += pad.axes[0]; y += pad.axes[1]; }
  }
  const axis = (v) => Math.round(Math.max(-1, Math.min(1, v)) * 127) + 128;
  Module._bdu_pad?.(buttons, axis(x), axis(y), finger ? 1 : 0, finger?.x ?? 0, finger?.y ?? 0);
}
(function poll() {  // gamepads have no events
  if (document.body.dataset.state === "running") { sendInput(); chooseButtons(); }
  requestAnimationFrame(poll);
})();

function moveFinger(event) {
  const box = $("canvas").getBoundingClientRect();
  finger = { id: event.pointerId, x: (event.clientX - box.x) / box.width * 480, y: (event.clientY - box.y) / box.height * 272 };
}
$("canvas").addEventListener("pointerdown", (e) => { if (!finger && e.button === 0) { $("canvas").setPointerCapture(e.pointerId); moveFinger(e); } });
$("canvas").addEventListener("pointermove", (e) => { if (finger?.id === e.pointerId) moveFinger(e); });
for (const type of ["pointerup", "pointercancel"])
  $("canvas").addEventListener(type, (e) => { if (finger?.id === e.pointerId) finger = null; });

for (const button of document.querySelectorAll("#touch button")) {
  const code = parseInt(button.dataset.button, 16);
  button.addEventListener("pointerdown", (e) => { e.preventDefault(); button.setPointerCapture(e.pointerId); touches.set(e.pointerId, code); button.classList.add("held"); });
  for (const type of ["pointerup", "pointercancel"])
    button.addEventListener(type, (e) => { touches.delete(e.pointerId); button.classList.remove("held"); });
  button.addEventListener("contextmenu", (e) => e.preventDefault());
}
function centreStick() {
  touchStick = [0, 0];
  $("stick").firstElementChild.style.translate = "";
}
function moveStick(event) {
  const box = $("stick").getBoundingClientRect();
  let x = (event.clientX - box.x) / box.width * 2 - 1;
  let y = (event.clientY - box.y) / box.height * 2 - 1;
  const length = Math.max(1, Math.hypot(x, y));
  touchStick = [x / length, y / length];
  $("stick").firstElementChild.style.translate = `${touchStick[0] * 75}% ${touchStick[1] * 75}%`;
}
$("stick").addEventListener("pointerdown", (e) => { $("stick").setPointerCapture(e.pointerId); moveStick(e); });
$("stick").addEventListener("pointermove", (e) => { if ($("stick").hasPointerCapture(e.pointerId)) moveStick(e); });
for (const type of ["pointerup", "pointercancel"])
  $("stick").addEventListener(type, centreStick);

$("skip").addEventListener("click", () => { Module._bdu_skip_module?.(); $("canvas").focus({ preventScroll: true }); });

// ---- saves ---------------------------------------------------------------------------------------

/** Debug mode has its own saves: the panel shows those of the game that runs, or is about to. */
const savesFolder = () => ((document.body.dataset.state === "ready" ? $("debug").checked : debugging) ? DEBUG_SAVES : SAVES);

function storeSaves() {
  return new Promise((done) => FS.syncfs(false, (error) => {
    if (error) $("save-message").textContent = "The browser could not store your save. Export it now.";
    done(!error);
  }));
}
function listFiles(folder) {
  return FS.readdir(folder).filter((n) => n !== "." && n !== "..").flatMap((name) => {
    const path = `${folder}/${name}`;
    return FS.isDir(FS.stat(path).mode) ? listFiles(path) : [path];
  });
}
$("export").addEventListener("click", () => {
  if (document.body.dataset.state === "loading") return;
  const folder = savesFolder();
  const files = Object.fromEntries(listFiles(folder).map((path) => {
    let text = "";
    for (const byte of FS.readFile(path)) text += String.fromCharCode(byte);
    return [path.slice(folder.length + 1), btoa(text)];
  }));
  if (Object.keys(files).length === 0) { $("save-message").textContent = "There are no saves yet."; return; }
  const link = document.createElement("a");
  link.href = URL.createObjectURL(new Blob([JSON.stringify({ format: "bdu2k5-saves-1", files })], { type: "application/json" }));
  link.download = `bdu2k5-${folder === DEBUG_SAVES ? "debug-" : ""}saves-${new Date().toISOString().slice(0, 10)}.json`;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 10000);
});
$("import").addEventListener("click", () => {
  if (document.body.dataset.state !== "ready") { $("save-message").textContent = "Reload the page and import before pressing Play."; return; }
  $("import-file").click();
});
$("import-file").addEventListener("change", async (event) => {
  try {
    const data = JSON.parse(await event.target.files[0].text());
    const files = Object.entries(data.files ?? {});
    const valid = ([path, text]) => /^PSP\/SAVEDATA\/ULUS10016[A-Z0-9]*\/[A-Z0-9_]+\.[A-Z0-9]+$/.test(path) && typeof text === "string";
    if (data.format !== "bdu2k5-saves-1" || files.length === 0 || !files.every(valid)) throw new Error("not a bdu2k5 save file");
    const decoded = files.map(([path, text]) => [path, Uint8Array.from(atob(text), (c) => c.charCodeAt(0))]);
    const folder = savesFolder();
    if (listFiles(folder).length > 0 && !confirm("Replace the saves in this browser with the imported ones?")) return;
    for (const [path, bytes] of decoded) {
      FS.mkdirTree(`${folder}/${path.slice(0, path.lastIndexOf("/"))}`);
      FS.writeFile(`${folder}/${path}`, bytes);
    }
    if (await storeSaves()) $("save-message").textContent = "Saves imported.";
  } catch (e) {
    $("save-message").textContent = `Nothing imported: ${e.message}.`;
  } finally { event.target.value = ""; }
});

// ---- start ---------------------------------------------------------------------------------------

if (typeof WebAssembly === "undefined" || typeof SharedArrayBuffer === "undefined") {
  // The first visit has no permission for threads yet: coi-serviceworker.js reloads the page with it.
  setTimeout(() => show(isSecureContext ? "This browser cannot run the game: it lacks WebAssembly threads."
                                        : "Open this page over https: without it, browsers do not allow threads.", true), 3000);
} else {
  const program = document.createElement("script");
  program.src = "bdu2k5.js";
  program.onerror = () => show("The program did not load. Check the connection and reload.", true);
  document.body.append(program);
}
