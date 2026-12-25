// The page around the game: the player's disc image, input, sound and saves.
// Its structure and texts follow the web portal of hell2k (AGPL-3.0-only, https://github.com/VFansss/hell2k).
"use strict";

const $ = (id) => document.getElementById(id);
const query = new URLSearchParams(location.search);
const SAVES = "/bomb2k5/ms0";                   // also the name of the browser's database: sites of one owner share storage
const DEBUG_SAVES = "/bomb2k5/ms0_debug";
const ISO_COPY = "bomb2k5-disc.iso";
const SETTINGS = "bomb2k5-settings";
const portal = document.documentElement.dataset;  // config/web-portal.json
const testing = query.has("test");

let settings = {};
try { settings = JSON.parse(localStorage.getItem(SETTINGS)) || {}; } catch { /* storage is off: use the defaults */ }
function remember(key, value) {
  settings[key] = value;
  try { localStorage.setItem(SETTINGS, JSON.stringify(settings)); } catch { /* the same */ }
}

// ---- the states of the page: loading, setup, ready, running, ended ------------------------------------

let state = "loading";
const touchScreen = matchMedia("(pointer: coarse)").matches || query.has("touch");
document.body.classList.toggle("touch", touchScreen);
const PANELS = { loading: "loading-overlay", setup: "onboarding-overlay", ready: "ready-overlay", ended: "ended-overlay" };
function setState(next) {
  state = next;
  document.body.dataset.state = $("stage").dataset.state = next;
  for (const [name, id] of Object.entries(PANELS)) $(id).hidden = name !== next;
  document.querySelector(`.play-row[data-slot="${next}"]`)?.append($("play-control"));  // one Play for two panels
  document.body.classList.toggle("touch-running", touchScreen && next === "running");
  $("menu-button").hidden = !(touchScreen && next === "running");
  updateSaveSync();
}
function show(text, wrong = false) {
  $("status").textContent = text;
  $("status").className = `status${wrong ? " err" : ""}`;
}
let noteTimer = 0;
function note(text) {
  $("note").textContent = text;
  clearTimeout(noteTimer);
  noteTimer = setTimeout(() => { $("note").textContent = ""; }, 8000);
}
function log(text) {
  $("log").textContent = ($("log").textContent + text + "\n").slice(-150000);
  $("log").scrollTop = $("log").scrollHeight;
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
  if (found !== portal.discId) throw new Error(`This is ${found || "another disc"}. bomb2k5 needs Smart Bomb, USA edition (${portal.discId}).`);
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

const megabytes = (file) => `${Math.round(file.size / (1 << 20))} MB`;
const usualSize = $("iso-size").textContent;
function choose(file, copy = false) {
  if (state !== "setup" && state !== "ready") return;
  chosen = file;
  fromCopy = copy;
  setState(copy ? "ready" : "setup");
  $("btn-start").disabled = !file;
  $("play-reason").textContent = file ? "" : "Choose your legal ISO file first.";
  $("step-drop").classList.toggle("is-done", !!file);
  $("dropzone").classList.toggle("has-file", !!file);
  $("iso-status").textContent = file ? `${file.name} (${megabytes(file)})` : "Nothing selected yet.";
  $("iso-size").textContent = file ? megabytes(file) : usualSize;
  $("ready-archive").textContent = copy ? `Your ISO (${megabytes(file)}) is kept in this browser` : "";
  show(copy ? "Ready to play" : file ? "ISO selected. Press Play." : "Select your ISO to play");
}
$("dropzone").addEventListener("click", () => $("file").click());
$("file").addEventListener("click", (e) => e.stopPropagation());  // it is inside the box, whose click opens it
$("dropzone").addEventListener("keydown", (e) => { if (e.key === "Enter" || e.key === " ") { e.preventDefault(); $("file").click(); } });
$("file").addEventListener("change", (e) => { if (e.target.files[0]) choose(e.target.files[0]); });
for (const type of ["dragenter", "dragover", "dragleave", "drop"]) {
  $("stage").addEventListener(type, (e) => {
    e.preventDefault();
    $("dropzone").classList.toggle("drag-over", type === "dragover" || type === "dragenter");
    if (type === "drop" && e.dataTransfer.files[0]) choose(e.dataTransfer.files[0]);
  });
}
$("btn-clear-iso").addEventListener("click", async () => {
  try { await (await storage()).removeEntry(ISO_COPY); } catch (e) {
    if (e.name !== "NotFoundError") { note(`The ISO could not be removed: ${e.message}`); return; }
  }
  choose(null);
  note("The ISO was removed. Your saves are still here.");
});

// ?seed=1234 makes every bomb the same one.
function fixedSeed() {
  const text = query.get("seed") ?? "";
  return /^\d{1,10}$/.test(text) && Number(text) <= 0xFFFFFFFF ? Number(text) : -1;
}

$("btn-start").addEventListener("click", async () => {
  if (!chosen) return;
  PageStorage.protect();  // not awaited: the game starts whatever the answer is
  startSound();  // browsers allow sound only after a click
  if ($("start-fullscreen").checked && !fullScreen) toggleFullScreen();
  $("btn-start").disabled = $("btn-clear-iso").disabled = true;
  $("play-reason").textContent = "Starting…";
  show("Starting…");
  try {
    await mountDisc(chosen);
  } catch (e) {
    $("play-reason").textContent = e.message;
    show("The ISO cannot be used", true);
    $("btn-start").disabled = $("btn-clear-iso").disabled = false;
    return;
  }
  if (!fromCopy && $("remember").checked)
    keepCopy(chosen).catch((e) => { log(`[page] no copy of the ISO kept: ${e.message}`); note("The browser could not keep the ISO: choose it again next time."); });
  debugging = $("debug").checked;
  setState("running");
  show("Running");
  showButtons(false);
  showDebug();
  // Firefox slows down pictures drawn by a thread, so there the drawing stays on the page's own.
  const threads = query.has("threads") ? query.get("threads") !== "0" : !navigator.userAgent.includes("Firefox/");
  const offscreen = typeof OffscreenCanvas !== "undefined" && !!new OffscreenCanvas(1, 1).getContext("webgl2");
  const webgl = query.get("video") !== "software" && (offscreen || !!document.createElement("canvas").getContext("webgl2"));
  Module._bomb_rate(Number($("rate").value));
  applyScale();
  if (Module._bomb_start(webgl, threads && offscreen, debugging, $("jit").checked, $("skip-intro").checked, fixedSeed())) $("canvas").focus({ preventScroll: true });
});
$("play-again").addEventListener("click", () => location.reload());

// ---- what the program tells the page ------------------------------------------------------------

const meter = { vblanks: 0, processor: 0, graphics: 0, worst: 0, flips: 0, from: 0 };
let software = null;

var Module = {
  canvas: $("canvas"),
  print: (text) => { console.log(text); log(text); },
  printErr: (text) => { console.warn(text); log(text); },
  preRun: [() => {
    for (const folder of [SAVES, DEBUG_SAVES]) {
      FS.mkdirTree(folder);
      FS.mount(IDBFS, {}, folder);
    }
    addRunDependency("saves");
    FS.syncfs(true, (error) => {
      if (error) console.warn("saves: the browser's storage does not open", error);
      showSave();
      removeRunDependency("saves");
    });
  }],
  onAbort: (why) => Module.onGameStopped(String(why)),
  async onProgramReady(version) {
    $("version-badge").textContent = version;
    Module.calledRun = true;  // the sync dialog reloads the page after a received save only when it sees this
    const copy = await findCopy();
    setState("setup");
    choose(copy, !!copy);
  },
  onGameStopped(why) {
    if (state === "ended") return;
    if (fullScreen) toggleFullScreen();
    $("ended-reason").textContent = why;
    setState("ended");
    show("Stopped", true);
    log(`[page] stopped: ${why}`);
  },
  onVblank(processor, graphics, flips, rate) {
    meter.vblanks++;
    meter.processor += processor;
    meter.graphics += graphics;
    meter.worst = Math.max(meter.worst, processor, graphics);
    if (meter.vblanks < 60) return;
    const place = Module.UTF8ToString(Module._bomb_minigame());
    if (place && place !== meter.place) log(`[page] ${meter.place = place}`);
    const now = performance.now();
    const seconds = (now - meter.from) / 1000;
    const report = {
      speed: Math.round(meter.vblanks / seconds / 59.94 * 100), fps: Math.round((flips - meter.flips) / seconds), rate,
      processor: +(meter.processor / meter.vblanks).toFixed(1), graphics: +(meter.graphics / meter.vblanks).toFixed(1),
      worst: Math.round(meter.worst), gaps: sound.gaps, reserve: sound.reserve,
    };
    if (meter.from > 0) {
      $("fps").textContent = $("readout").textContent = `${report.fps} FPS · ${report.speed}%`;
      if (testing) console.log("[meter] " + JSON.stringify(report));
    }
    Object.assign(meter, { vblanks: 0, processor: 0, graphics: 0, worst: 0, flips, from: now });
  },
  onBomb(seed) {
    $("seed").textContent = `Seed ${seed}`;
    if (testing) console.log(`[seed] ${seed}`);
  },
  onNameRequest(text, limit) {
    $("name-field").value = text;
    $("name-field").maxLength = limit;
    openDialog("name-modal");
    $("name-field").select();
  },
  onPicture(pixels) {
    software ??= $("canvas").getContext("2d");
    software.putImageData(new ImageData(new Uint8ClampedArray(pixels), 480, 272), 0, 0);
  },
  onSound(samples) {
    const data = new Float32Array(samples.length);
    let peak = 0;
    for (let i = 0; i < samples.length; i++) {
      data[i] = samples[i] / 32768;
      peak = Math.max(peak, Math.abs(data[i]));
    }
    if (peak > 0) sound.heard = performance.now();
    if (!sound.node || sound.context.state !== "running") return;
    sound.node.port.postMessage(data, [data.buffer]);
  },
  pspSavesChanged() {
    clearTimeout(Module.saving);
    Module.saving = setTimeout(storeSaves, 200);
  },
};
window.Module = Module;
// An error inside the program leaves it unusable: say so, instead of a picture that stands still.
addEventListener("error", (e) => {
  log(`[page] error: ${e.message}`);
  if (state === "running" && e.error instanceof WebAssembly.RuntimeError) Module.onGameStopped(e.message);
});
addEventListener("unhandledrejection", (e) => log(`[page] error: ${e.reason}`));

// ---- sound --------------------------------------------------------------------------------------

const sound = { context: null, node: null, volume: null, gaps: 0, reserve: 0, heard: 0 };  // heard: when the game last made a sound
/** The browser may suspend the sound on its own, for example when the headphones change. It is not for the player to notice. */
function wakeSound() {
  if (!document.hidden && sound.context && sound.context.state !== "running") sound.context.resume().catch(() => {});  // else at the next touch or key
}
for (const type of ["pointerdown", "keydown"]) addEventListener(type, wakeSound, true);
async function startSound() {
  if (sound.context) { sound.context.resume(); return; }
  try {
    sound.context = new AudioContext({ latencyHint: "interactive" });
    sound.context.onstatechange = () => { log(`[page] sound ${sound.context.state}${document.hidden ? ", page hidden" : ""}`); wakeSound(); };
    await sound.context.audioWorklet.addModule("audio.js");
    sound.volume = new GainNode(sound.context, { gain: settings.muted ? 0 : 1 });
    sound.node = new AudioWorkletNode(sound.context, "game-sound", { outputChannelCount: [2] });
    sound.node.port.onmessage = ({ data }) => Object.assign(sound, data);
    sound.node.onprocessorerror = () => log("[page] the sound's processor failed");
    sound.node.connect(sound.volume).connect(sound.context.destination);
  } catch (e) { console.warn("no sound:", e); }
}
function toggleSound() {
  remember("muted", !settings.muted);
  if (sound.volume) sound.volume.gain.value = settings.muted ? 0 : 1;
  showMute();
}
function showMute() { $("sound").textContent = $("tm-mute").textContent = settings.muted ? "Unmute" : "Mute"; }
$("sound").addEventListener("click", () => { toggleSound(); backToGame(); });
showMute();
document.addEventListener("visibilitychange", () => {
  if (document.hidden) sound.context?.suspend();
  else sound.context?.resume();
});

// ---- picture --------------------------------------------------------------------------------------

function backToGame() { if (state === "running") $("canvas").focus({ preventScroll: true }); }
function applyScale() {
  const fixed = Number($("scale").value);
  const box = $("canvas").getBoundingClientRect();
  const fit = Math.ceil(Math.max(box.width / 480, box.height / 272) * devicePixelRatio - 0.05);
  const scale = fixed || Math.max(1, Math.min(4, fit));
  const fitting = Math.max(1, Math.min(4, fit));
  for (const list of [$("scale"), $("tm-scale")]) list.options[0].textContent = `Fit the screen (${480 * fitting}×${272 * fitting})`;
  Module._bomb_scale?.(scale);
}
function setting(id, apply) {
  if (settings[id] !== undefined) $(id).value = settings[id];
  if (query.has(id)) $(id).value = query.get(id);
  $(id).addEventListener("change", () => {
    remember(id, $(id).value);
    apply();
  });
}
/** The same for a checkbox. In the address, ?name=0 turns it off and ?name or ?name=1 on. */
function option(id, otherwise, apply) {
  $(id).checked = query.has(id) ? query.get(id) !== "0" : settings[id] ?? otherwise;
  $(id).addEventListener("change", () => {
    remember(id, $(id).checked);
    apply();
  });
  apply();
}
let debugging = false;  // the game is running in debug mode, which lasts until the page is reloaded
function showCounter() {
  $("fps").hidden = !$("counter").checked;
  $("readout").hidden = !$("counter").checked;
  $("tm-fps").textContent = $("counter").checked ? "Hide FPS" : "Show FPS";
}
function showDebug() {
  $("skip").hidden = !(state === "running" && debugging);
  $("seed").hidden = !(state === "running" ? debugging : $("debug").checked);
  $("debug-message").textContent = debugging && !$("debug").checked ? "Reload the page to leave debug mode." : "";
  updateSaveSync();
}
option("counter", false, showCounter);
option("jit", true, () => Module._bomb_jit?.($("jit").checked));
option("skip-intro", false, () => {});  // read when the game starts
option("debug", false, () => {
  if (state === "running" && $("debug").checked && !debugging) {
    debugging = true;
    Module._bomb_debug();
  }
  showDebug();
  showSave();
});
option("start-fullscreen", false, () => { $("opt-start-fs").checked = $("start-fullscreen").checked; });
$("opt-start-fs").addEventListener("change", () => { if ($("opt-start-fs").checked !== $("start-fullscreen").checked) $("start-fullscreen").click(); });
setting("scale", applyScale);
applyScale();
setting("rate", () => Module._bomb_rate?.(Number($("rate").value)));
new ResizeObserver(() => { if (state === "running") applyScale(); }).observe($("canvas"));

let fullScreen = false;
function showFullScreen() {
  document.body.classList.toggle("immersive", fullScreen && !touchScreen);
  $("fullscreen").lastElementChild.textContent = $("tm-fullscreen").textContent = fullScreen ? "Exit fullscreen" : "Fullscreen";
}
/** The whole page goes full screen, so that the bar with the options stays reachable. Without the browser's help (iPhone) it still fills the window. */
function toggleFullScreen() {
  fullScreen = !fullScreen;
  if (!fullScreen) { if (document.fullscreenElement) document.exitFullscreen(); }
  else document.documentElement.requestFullscreen?.({ navigationUI: "hide" }).then(() => {
    navigator.keyboard?.lock?.(["Escape"]).catch?.(() => {});
    if (touchScreen) screen.orientation?.lock?.("landscape").catch(() => {});
  }).catch(() => {});
  showFullScreen();
  backToGame();
}
document.addEventListener("fullscreenchange", () => {
  if (document.fullscreenElement || !fullScreen) return;
  fullScreen = false;
  showFullScreen();
});
$("fullscreen").addEventListener("click", toggleFullScreen);

// ---- options, menu of the touch screen, tabs, notices ---------------------------------------------

/** While one of these is open the game receives no input. */
const DIALOGS = { "options-modal": "opt-close", "touch-menu": "tm-resume", "name-modal": "name-cancel" };
const dialogOpen = () => window.hell2kMemoryCardOpen || Object.keys(DIALOGS).some((id) => !$(id).hidden);
let opener = null;
function openDialog(id) {
  opener = document.activeElement;
  release();
  $(id).hidden = false;
  $(DIALOGS[id]).focus({ preventScroll: true });
}
function closeDialog(id) {
  if (id === "name-modal" && !$(id).hidden) answerName(null);
  $(id).hidden = true;
  if (state === "running") backToGame();
  else opener?.focus?.();
}
for (const [id, close] of Object.entries(DIALOGS)) {
  // Only a press that began on the backdrop closes: lifting the finger after HOLD MENU also ends there.
  let pressed = false;
  $(id).addEventListener("pointerdown", (e) => { pressed = e.target === $(id); });
  $(id).addEventListener("click", (e) => { if (pressed && e.target === $(id)) closeDialog(id); pressed = false; });
  $(close).addEventListener("click", () => closeDialog(id));
  $(id).addEventListener("keydown", (e) => {
    if (e.key === "Escape") { e.stopPropagation(); closeDialog(id); }
    if (e.key !== "Tab") return;
    const inside = [...$(id).querySelectorAll("button, input, select")].filter((x) => !x.disabled && x.offsetParent);
    const last = e.shiftKey ? inside[0] : inside.at(-1);
    if (document.activeElement === last) { e.preventDefault(); (e.shiftKey ? inside.at(-1) : inside[0]).focus(); }
  });
}
/** The game asked for the name of a profile, and waits. `null`: the player gave up. */
function answerName(name) {
  for (const letter of name ?? "") Module._bomb_name_letter(letter.charCodeAt(0));
  Module._bomb_name_done(name === null ? 1 : 0);
}
$("name-form").addEventListener("submit", (e) => {
  e.preventDefault();
  answerName($("name-field").value);
  $("name-modal").hidden = true;
  backToGame();
});

$("options-btn").addEventListener("click", () => openDialog("options-modal"));

/** On a phone the menu opens by holding its button, as in the Android app, so that no tap opens it by mistake. */
let menuTimer = 0;
let menuDown = 0;
const startInMenu = () => !$("touch").hidden && $("touch").matches(".away:not(.scene)");  // then a tap on it is Start
$("menu-button").addEventListener("pointerdown", (e) => {
  e.preventDefault();
  menuDown = e.timeStamp;
  $("menu-button").classList.add("held");
  menuTimer = setTimeout(() => { $("menu-button").classList.remove("held"); $("tm-scale").value = $("scale").value; openDialog("touch-menu"); }, 650);
});
for (const type of ["pointerup", "pointercancel", "pointerleave"])
  $("menu-button").addEventListener(type, () => { clearTimeout(menuTimer); $("menu-button").classList.remove("held"); });
$("menu-button").addEventListener("pointerup", (e) => {
  if (!startInMenu() || e.timeStamp - menuDown > 350) return;  // longer is a hold given up
  touches.set("menu", KEYS.Enter);
  setTimeout(() => touches.delete("menu"), 100);
});
$("menu-button").addEventListener("contextmenu", (e) => e.preventDefault());
$("menu-button").addEventListener("keydown", (e) => { if (e.key === "Enter" || e.key === " ") { e.preventDefault(); openDialog("touch-menu"); } });
$("tm-scale").addEventListener("change", () => { $("scale").value = $("tm-scale").value; $("scale").dispatchEvent(new Event("change")); });
$("tm-mute").addEventListener("click", toggleSound);
$("tm-fps").addEventListener("click", () => $("counter").click());
for (const [id, action] of Object.entries({
  "tm-mc": () => window.hell2kOpenMemoryCard?.(), "tm-options": () => openDialog("options-modal"), "tm-fullscreen": toggleFullScreen,
  "tm-diag": () => $("copy-diag").click(), "tm-export": () => $("export-saves").click(), "tm-import": () => $("import-saves").click(),
})) $(id).addEventListener("click", () => { closeDialog("touch-menu"); action(); });

const tabs = [...document.querySelectorAll('.tabs [role="tab"]')];
function selectTab(tab) {
  for (const each of tabs) {
    each.setAttribute("aria-selected", String(each === tab));
    each.tabIndex = each === tab ? 0 : -1;
    $(each.getAttribute("aria-controls")).hidden = each !== tab;
  }
}
for (const tab of tabs) {
  tab.addEventListener("click", () => selectTab(tab));
  tab.addEventListener("keydown", (e) => {
    const step = { ArrowRight: 1, ArrowLeft: -1 }[e.key];
    if (!step) return;
    const shown = tabs.filter((t) => t.offsetParent);
    const next = shown[(shown.indexOf(tab) + step + shown.length) % shown.length];
    selectTab(next);
    next.focus();
  });
}

/** On a phone the Memory Card comes first. The elements really move, so that the keyboard and screen readers follow what is seen. */
const compact = matchMedia("(max-width: 680px), (hover: none) and (pointer: coarse)");
function orderSections() {
  if (compact.matches) $("portal-notice").before($("saves-section"), $("mobile-play"));
  else { $("portal-notice").after($("mobile-play")); $("player").after($("saves-section")); }
}
orderSections();
compact.addEventListener("change", orderSections);

/** ?notice=firefox, firefox-mobile or mobile shows that one on any browser. */
(function showNotice() {
  try { if (sessionStorage.getItem("bomb2k5-notice-dismissed")) return; } catch { /* storage is off */ }
  const forced = query.get("notice");
  const firefox = forced ? forced.startsWith("firefox") : /Firefox\//.test(navigator.userAgent);
  const mobile = forced ? forced.endsWith("mobile") : matchMedia("(pointer: coarse)").matches;
  const native = portal.nativeDownloads === "true";
  const link = Object.assign(document.createElement("a"), { href: "#download-native" });
  if (firefox && portal.firefoxNotice === "true") {
    const praise = document.createElement("strong");
    praise.textContent = "We love Firefox, but…";
    $("portal-notice-text").append(praise, " here the game draws on the page's own thread, which can lower the frame rate. For smoother play, try a Chromium-based browser");
    if (native) { link.textContent = "try the native build"; $("portal-notice-text").append(" or ", link); }
    $("portal-notice-text").append(". Thanks for helping keep the web open and independent.");
  } else if (mobile && native && portal.mobileNotice === "true") {
    link.textContent = "Get the native build";
    $("portal-notice-text").append("On mobile, the native build can run faster and use less battery. ", link, ".");
  } else return;
  $("portal-notice").hidden = false;
  $("portal-notice-close").addEventListener("click", () => {
    $("portal-notice").hidden = true;
    try { sessionStorage.setItem("bomb2k5-notice-dismissed", "1"); } catch { /* the same */ }
  });
})();

$("copy-diag").addEventListener("click", async () => {
  const report = [
    "=== bomb2k5 diagnostics ===", `Version: ${$("version-badge").textContent}`, `Browser: ${navigator.userAgent}`,
    `Isolated: ${window.crossOriginIsolated}`, `Storage: ${PageStorage.state()}`, `Status: ${$("status").textContent}`, `Speed: ${$("fps").textContent}`,
    `Sound: ${sound.context?.state ?? "off"}, ${sound.gaps} holes, reserve ${sound.reserve} ms, last from the game ${sound.heard ? Math.round((performance.now() - sound.heard) / 1000) + " s ago" : "never"}`,
    `Options: ${JSON.stringify(settings)}`, "--- recent log ---", ...$("log").textContent.trim().split("\n").slice(-80),
  ].join("\n");
  try { await navigator.clipboard.writeText(report); note("Diagnostics copied to the clipboard."); }
  catch { window.prompt("Copy the diagnostics:", report); }
});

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
let taps = 0;  // on the picture, without using a button in between
const TAPS_TO_HIDE = 4;
const LONG_TAP = 500;  // ms: a finger that stays counts as one more tap each time
let tapCounted = 0;
let controls = null;  // config/controls.json
let minigame = null;  // the one whose buttons are shown
fetch("controls.json").then((r) => r.json()).then((c) => { controls = c; }, (e) => console.warn("controls.json:", e));
let finger = null;  // on the picture: { id, x, y } in pixels of 480x272, for the puzzles that can be touched

let onPicture = settings.onPicture ?? true;  // the player touches the picture, and wants no buttons where it can be touched
$("touch").classList.toggle("away", onPicture);

/** Where the picture itself can be touched, touching it sends the buttons away. Start goes into HOLD MENU, and the gamepad brings them back. */
function putAway(away) {
  onPicture = away;
  remember("onPicture", away);
  taps = 0;
  $("touch").classList.toggle("away", away);
  nameMenu();
}
function nameMenu() { $("menu-button").lastElementChild.textContent = startInMenu() ? "START - HOLD MENU" : "HOLD MENU"; }
function countTaps(more) {
  if ($("touch").matches(".away") || !controls?.touch.includes(minigame)) return;
  taps += more;
  if (taps >= TAPS_TO_HIDE) putAway(true);
}
$("show-buttons").addEventListener("click", () => putAway(false));

/** Real buttons hide those on the screen, until the next touch. */
function showButtons(physical) {
  $("touch").hidden = !touchScreen || physical;
  nameMenu();
  if (!$("touch").hidden) return;
  touches.clear();
  centreStick();
  for (const button of document.querySelectorAll("#touch .held")) button.classList.remove("held");
}
addEventListener("pointerdown", (e) => {
  if (e.pointerType !== "touch") return;
  if (e.target !== $("canvas")) taps = 0;
  else if (!$("touch").hidden) { tapCounted = e.timeStamp; countTaps(1); }
  showButtons(false);
}, true);

for (const type of ["pointermove", "pointerup"]) $("canvas").addEventListener(type, (e) => {
  const stayed = e.pointerType === "touch" ? Math.floor((e.timeStamp - tapCounted) / LONG_TAP) : 0;
  if (stayed > 0) { tapCounted = e.timeStamp; countTaps(stayed); }
});

/** Only the buttons that the minigame on the screen needs, so that the picture stays free. */
function chooseButtons() {
  if (!controls || $("touch").hidden) return;
  const now = Module.UTF8ToString(Module._bomb_minigame());
  $("touch-defuse").hidden = !(debugging && now !== "Bomb" && now in controls.minigames);
  if (now === minigame) return;
  minigame = now;
  const skipping = now === "Skipping";  // nothing to press until the title screen
  const scene = now === "Scene" || skipping;  // only a way to skip it
  $("touch").classList.toggle("scene", scene);
  $("btn-touch-start").textContent = scene ? "Skip" : "Start";
  if (now && !scene) $("touch").classList.toggle("away", onPicture && controls.touch.includes(now));  // not while loading
  nameMenu();
  const shown = skipping ? [] : scene ? controls.scenes : [...controls.always, ...(controls.minigames[now] ?? controls.menus)];
  if (controls.cancel.includes(now)) shown.push("cancel");
  for (const element of document.querySelectorAll("#touch [data-name]")) {
    element.classList.toggle("unused", !shown.includes(element.dataset.name));
    element.classList.toggle("kept", element.dataset.name === "cancel" || !!controls.kept[now]?.includes(element.dataset.name));
  }
}

function onKey(event, down) {
  if (state !== "running" || dialogOpen() || event.ctrlKey || event.altKey || event.metaKey) return;
  if (/^(SELECT|INPUT|BUTTON|SUMMARY|A)$/.test(event.target.tagName)) return;
  if (down && !event.repeat && (event.code === "F11" || event.code === "KeyF")) { event.preventDefault(); toggleFullScreen(); return; }
  if (down && !event.repeat && event.code === "F10" && debugging) { event.preventDefault(); Module._bomb_skip_module(); return; }
  if (!(event.code in KEYS) && !(event.code in STICK)) return;
  event.preventDefault();
  showButtons(true);
  if (down) held.add(event.code);
  else held.delete(event.code);
  sendInput();
}
addEventListener("keydown", (e) => onKey(e, true));
addEventListener("keyup", (e) => onKey(e, false));
function release() { held.clear(); touches.clear(); finger = null; centreStick(); }
addEventListener("blur", release);

function sendInput() {
  if (dialogOpen()) { Module._bomb_pad?.(0, 128, 128, 0, 0, 0); return; }
  let buttons = 0, connected = false;
  let [x, y] = touchStick;
  for (const code of held) {
    buttons |= KEYS[code] || 0;
    if (STICK[code]) { x += STICK[code][0]; y += STICK[code][1]; }
  }
  for (const button of touches.values()) buttons |= button;
  for (const pad of navigator.getGamepads?.() ?? []) {
    if (!pad || pad.mapping !== "standard") continue;
    connected = true;
    const moved = Math.hypot(pad.axes[0], pad.axes[1]) > 0.15;
    if (!$("touch").hidden && (moved || pad.buttons.some((b) => b.pressed))) showButtons(true);
    pad.buttons.forEach((b, i) => { if (b.pressed) buttons |= GAMEPAD[i] || 0; });
    if (moved) { x += pad.axes[0]; y += pad.axes[1]; }
  }
  if (connected !== !!$("gamepad-pill").textContent) $("gamepad-pill").textContent = connected ? "Gamepad connected" : "";
  const axis = (v) => Math.round(Math.max(-1, Math.min(1, v)) * 127) + 128;
  Module._bomb_pad?.(buttons, axis(x), axis(y), finger ? 1 : 0, finger?.x ?? 0, finger?.y ?? 0);
}
(function poll() {  // gamepads have no events
  if (state === "running") { sendInput(); chooseButtons(); drawFingerStick(); }
  requestAnimationFrame(poll);
})();

/** In the puzzles where the finger is a stick, it is drawn where the finger came down. */
function drawFingerStick() {
  const [x, y, knobX, knobY] = [0, 1, 2, 3].map((i) => Module._bomb_finger_stick(i));
  const stick = $("finger-stick");
  stick.hidden = x <= -1000;
  if (stick.hidden) return;
  const REACH = 36;  // kReach in board_touch.cpp
  const box = $("canvas").getBoundingClientRect(), stage = stick.offsetParent.getBoundingClientRect(), scale = box.width / 480;
  stick.style.left = `${box.x - stage.x + x * scale}px`;
  stick.style.top = `${box.y - stage.y + y * scale}px`;
  stick.style.width = stick.style.height = `${2 * REACH * scale}px`;
  stick.firstElementChild.style.left = `${50 + (knobX - x) / REACH * 50}%`;
  stick.firstElementChild.style.top = `${50 + (knobY - y) / REACH * 50}%`;
}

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

$("touch-defuse").addEventListener("click", () => Module._bomb_skip_module());
$("skip").addEventListener("click", () => { Module._bomb_skip_module(); backToGame(); });

// ---- saves ---------------------------------------------------------------------------------------

/** Debug mode has its own saves: the card shows those of the game that runs, or is about to. */
const savesFolder = () => `${(state === "running" ? debugging : $("debug").checked) ? DEBUG_SAVES : SAVES}/PSP/SAVEDATA/${Saves.FOLDER}`;

function readSave(folder) {
  try {
    const path = `${folder}/${Saves.FILE}`;
    return Saves.summarizeSave(FS.readFile(path), FS.stat(path).mtime);
  } catch { return null; }
}
function showSave() {
  if (typeof FS === "undefined") return;
  const folder = savesFolder();
  Saves.renderCard($("mc-inline-status"), folder.startsWith(DEBUG_SAVES) ? "Debug mode Memory Card" : "Browser Memory Card", readSave(folder));
}
function storeSaves() {
  showSave();
  return new Promise((done) => FS.syncfs(false, (error) => {
    if (error) note("The browser could not store your save. Export it now.");
    done(!error);
  }));
}
$("export-saves").addEventListener("click", () => {
  const folder = savesFolder();
  if (typeof FS === "undefined" || !FS.analyzePath(folder).exists) { note("No saves yet."); return; }
  const files = FS.readdir(folder).filter((n) => n !== "." && n !== ".." && !n.endsWith(".bak"))
    .map((name) => ({ name: `${Saves.FOLDER}/${name}`, data: FS.readFile(`${folder}/${name}`) }));
  const link = document.createElement("a");
  link.href = URL.createObjectURL(Saves.makeZip(files));
  link.download = `bomb2k5-${folder.startsWith(DEBUG_SAVES) ? "debug-" : ""}saves-${new Date().toISOString().slice(0, 10)}.zip`;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 10000);
});
$("import-saves").addEventListener("click", () => { if (typeof FS !== "undefined") $("import-file").click(); });
$("import-file").addEventListener("change", async (event) => {
  try {
    const files = await Saves.filesOfSave(await event.target.files[0].arrayBuffer());
    const folder = savesFolder(), before = readSave(folder);
    const after = Saves.summarizeSave(files.get(Saves.FILE), Date.now());
    const lost = Saves.computeDelta(before, after).regressions;
    if (before && !confirm(`Replace your save?\n\nNow: ${Saves.describe(before)}\nImported: ${Saves.describe(after)}${lost.length ? `\n\nYou lose ${lost.join(", ")}.` : ""}`)) return;
    FS.mkdirTree(folder);
    for (const [name, bytes] of files) FS.writeFile(`${folder}/${name}`, bytes);
    if (!await storeSaves()) return;
    PageStorage.protect();
    if (state === "running") location.reload();  // the running game would write its own save over this one
    else note("Saves imported.");
  } catch (e) {
    note(`Nothing imported: ${e.message}.`);
  } finally { event.target.value = ""; }
});

// Sync between devices, by hell2k's memory_card.js: it never touches the saves of debug mode.
function updateSaveSync() {
  const blocked = debugging || $("debug").checked;
  $("memory-card-btn").disabled = $("tm-mc").disabled = blocked;
  $("save-sync-debug-note").hidden = !blocked;
  $("save-sync-debug-note").textContent = $("debug").checked ? "Sync is not available in debug mode." : "Reload the page to sync after using debug mode.";
}
window.hell2kSaveSyncAllowed = () => !debugging && !$("debug").checked;

PageStorage.refresh();

// ---- start ---------------------------------------------------------------------------------------

if (typeof WebAssembly === "undefined" || typeof SharedArrayBuffer === "undefined") {
  // The first visit has no permission for threads yet: coi-serviceworker.js reloads the page with it.
  setTimeout(() => show(isSecureContext ? "This browser cannot run the game: it lacks WebAssembly threads."
                                        : "Open this page over https: without it, browsers do not allow threads.", true), 3000);
} else {
  const program = document.createElement("script");
  program.src = "bomb2k5.js";
  program.onerror = () => show("The program did not load. Check the connection and reload.", true);
  document.body.append(program);
}
