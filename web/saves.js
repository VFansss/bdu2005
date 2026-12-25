// What is inside a Smart Bomb save (docs/SAVEDATA.md), the card that shows it, and ZIP backups.
// The ZIP functions are adapted from the web portal of hell2k (AGPL-3.0-only, https://github.com/VFansss/hell2k).
"use strict";

const Saves = (() => {
  const FOLDER = "ULUS10016", FILE = "BOMBSAVE.BIN";
  const SIZE = 6932, PROFILE = 0x900, PROFILES = 3;
  const RECORDS_BEFORE = [
    ...Array(10).fill(1000),                                                          // story, points
    ...[10, 10, 10, 15, 15, 20, 20, 25, 25, 25].map((minutes) => minutes * 60000),  // challenges, milliseconds
    ...Array(4).fill(1000), ...Array(3).fill(1000), ...Array(8).fill(30 * 60000),   // arcade, special
  ];
  const two = (n) => String(n).padStart(2, "0");

  function nameHash(name) {
    let value = 0;
    for (const char of name.toLowerCase()) value = (Math.imul(value, 0x183) + char.charCodeAt(0)) >>> 0;
    return value;
  }

  function md5(bytes) {
    const shifts = [[7, 12, 17, 22], [5, 9, 14, 20], [4, 11, 16, 23], [6, 10, 15, 21]];
    const padded = new Uint8Array(((bytes.length + 8 >> 6) + 1) * 64);
    padded.set(bytes);
    padded[bytes.length] = 0x80;
    const view = new DataView(padded.buffer);
    view.setUint32(padded.length - 8, bytes.length * 8, true);
    let state = [0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476];
    for (let block = 0; block < padded.length; block += 64) {
      let [a, b, c, d] = state;
      for (let i = 0; i < 64; i++) {
        const round = i >> 4;
        const mix = [(b & c) | (~b & d), (d & b) | (~d & c), b ^ c ^ d, c ^ (b | ~d)][round];
        const word = block + 4 * ([i, 5 * i + 1, 3 * i + 5, 7 * i][round] & 15);
        const sum = a + mix + Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) + view.getUint32(word, true) | 0;
        const shift = shifts[round][i & 3];
        [a, d, c, b] = [d, c, b, b + (sum << shift | sum >>> 32 - shift) | 0];
      }
      state = [state[0] + a, state[1] + b, state[2] + c, state[3] + d];
    }
    const out = new DataView(new ArrayBuffer(16));
    state.forEach((value, i) => out.setUint32(i * 4, value, true));
    return new Uint8Array(out.buffer);
  }

  async function sha256Hex(bytes) {
    return [...new Uint8Array(await crypto.subtle.digest("SHA-256", bytes))].map((b) => b.toString(16).padStart(2, "0")).join("");
  }

  function readProfile(bytes, at) {
    let end = at;
    while (end < at + 256 && bytes[end] !== 0) end++;
    const name = new TextDecoder().decode(bytes.subarray(at, end));
    if (name === "_emptyslot" || name === "") return null;
    const view = new DataView(bytes.buffer, bytes.byteOffset);
    const values = new Map();
    for (let i = at + 0x100; i < at + PROFILE; i += 8) values.set(view.getUint32(i, true), view.getUint32(i + 4, true));
    const value = (key) => values.get(nameHash(key)) ?? 0;
    const open = (...keys) => keys.filter((key) => value(key) !== 0).length;
    const numbers = (prefix, count) => Array.from({ length: count }, (_, i) => `${prefix}${two(i + 1)}`);
    const records = [
      ...numbers("HISCORE_STORY", 10), ...numbers("HISCORE_CHALLENGE", 10),
      ...["EASY", "MEDIUM", "HARD", "EXTREME"].map((level) => `HISCORE_ARCADE${level}`), ...numbers("HISCORE_SPECIAL", 11),
    ];
    const stages = Array.from({ length: 9 }, (_, i) => `_STORY${two(i + 2)}`);
    const finished = open("_ENDSTORY");
    return {
      name,
      story: Math.min(10, open(...stages) + finished),       // bombs defused: each one opens the next
      challenges: Math.min(10, open(...stages) + finished),  // Challenge n opens with bomb n + 1
      arcade: open("_ARCADE_EASY", "_ARCADE_MEDIUM", "_ARCADE_HARD", "_ENDARCADE"),
      records: records.filter((key, i) => value(key) !== RECORDS_BEFORE[i]).length,
      special: finished !== 0,
    };
  }

  /** Throws when the bytes are not a save that the game would load. */
  function summarizeSave(bytes, savedAt) {
    if (bytes.length !== SIZE || String.fromCharCode(...bytes.subarray(0, 4)) !== "CORE") throw new Error("this is not a Smart Bomb save");
    if (md5(bytes.subarray(20)).some((b, i) => b !== bytes[4 + i])) throw new Error("this save is damaged");
    return {
      updatedAt: new Date(savedAt).toISOString(),
      profiles: Array.from({ length: PROFILES }, (_, i) => readProfile(bytes, 20 + i * PROFILE)),
    };
  }

  const PARTS = [["story", "Story", 10], ["challenges", "Challenges", 10], ["arcade", "Arcade", 4], ["records", "Records", 35]];

  /** What replacing `before` with `after` changes, profile by profile. */
  function computeDelta(before, after) {
    if (!after) return null;
    const regressions = [], profiles = [];
    let gain = !before;
    for (let i = 0; i < PROFILES; i++) {
      const old = before?.profiles?.[i] ?? null, now = after.profiles?.[i] ?? null;
      const change = {};
      if (old && !now) regressions.push(`profile ${old.name}`);
      else if (old && now && old.name !== now.name) regressions.push(`profile ${old.name} (it becomes ${now.name})`);
      else if (now) {
        for (const [key, label] of PARTS) {
          change[key] = (Number(now[key]) || 0) - (old ? old[key] : 0);
          if (change[key] < 0) regressions.push(`${-change[key]} ${label.toLowerCase()} of ${now.name}`);
          if (change[key] > 0) gain = true;
        }
        if (!old) gain = true;
      }
      profiles.push(before ? change : {});
    }
    return { profiles, regressions, isPureUpgrade: gain && regressions.length === 0 };
  }

  function make(tag, className, ...content) {
    const element = document.createElement(tag);
    if (className) element.className = className;
    element.append(...content);
    return element;
  }

  function bar([key, label, total], profile, change) {
    const have = Math.max(0, Math.min(total, Number(profile[key]) || 0));
    const figures = make("span", "", make("b", "", `${have} / ${total}`));
    if (change?.[key]) figures.append(make("span", `mc-delta ${change[key] > 0 ? "pos" : "neg"}`, `${change[key] > 0 ? "+" : ""}${change[key]}`));
    const fill = make("div", `mc-bar-fill mc-bar-${key}`);
    fill.style.width = `${have / total * 100}%`;
    return make("div", "mc-bar-row", make("div", "mc-bar-lbl", make("span", "", label), figures), make("div", "mc-bar-track", fill));
  }

  function renderCard(element, title, summary, delta) {
    element.replaceChildren(make("div", "mc-card-head", make("b", "", title)));
    if (!summary) { element.append(make("div", "mc-none", "No savegame found on this device.")); return; }
    const when = new Date(summary.updatedAt);
    if (!Number.isNaN(when.getTime()))
      element.append(make("div", "mc-date", `Saved: ${when.toLocaleString("en-US", { dateStyle: "medium", timeStyle: "short" })}`));
    const list = make("div", "mc-profiles");
    for (let i = 0; i < PROFILES; i++) {
      const profile = summary.profiles?.[i];
      if (!profile) { list.append(make("div", "mc-profile mc-empty", `Profile ${i + 1} is free`)); continue; }
      list.append(make("div", "mc-profile",
        make("div", "mc-player-row", make("span", "mc-player", String(profile.name).slice(0, 32)), ...(profile.special ? [make("span", "mc-money", "Story finished")] : [])),
        make("div", "mc-bars", ...PARTS.map((part) => bar(part, profile, delta?.profiles[i])))));
    }
    element.append(list);
  }

  const describe = (summary) => summary.profiles.filter(Boolean).map((p) => `${p.name}, story ${p.story} / 10`).join("; ") || "no profiles";

  // ---- ZIP ----

  const CRC = Uint32Array.from({ length: 256 }, (_, n) => {
    for (let k = 0; k < 8; k++) n = n & 1 ? 0xEDB88320 ^ (n >>> 1) : n >>> 1;
    return n;
  });
  const crc32 = (data) => ~data.reduce((c, byte) => CRC[(c ^ byte) & 255] ^ (c >>> 8), -1) >>> 0;

  /** files: [{ name, data }], stored without compression. */
  function makeZip(files, now = new Date()) {
    const time = (now.getHours() << 11) | (now.getMinutes() << 5) | (now.getSeconds() >> 1);
    const date = ((now.getFullYear() - 1980) << 9) | ((now.getMonth() + 1) << 5) | now.getDate();
    const parts = [], central = [];
    let offset = 0, listSize = 0;
    for (const { name: text, data } of files) {
      const name = new TextEncoder().encode(text);
      const common = new DataView(new ArrayBuffer(26));  // the same fields in both headers
      common.setUint16(0, 20, true); common.setUint16(2, 0x800, true); common.setUint16(6, time, true); common.setUint16(8, date, true);
      common.setUint32(10, crc32(data), true); common.setUint32(14, data.length, true); common.setUint32(18, data.length, true);
      common.setUint16(22, name.length, true);
      const rest = new DataView(new ArrayBuffer(14));
      rest.setUint32(10, offset, true);
      parts.push(Uint8Array.of(0x50, 0x4B, 3, 4), common, name, data);
      central.push(Uint8Array.of(0x50, 0x4B, 1, 2, 20, 0), common, rest, name);
      offset += 30 + name.length + data.length;
      listSize += 46 + name.length;
    }
    const end = new DataView(new ArrayBuffer(22));
    end.setUint32(0, 0x06054b50, true); end.setUint16(8, files.length, true); end.setUint16(10, files.length, true);
    end.setUint32(12, listSize, true); end.setUint32(16, offset, true);
    return new Blob([...parts, ...central, end], { type: "application/zip" });
  }

  async function readZip(buffer) {
    const view = new DataView(buffer), bytes = new Uint8Array(buffer), files = [];
    let end = bytes.length - 22;
    while (end >= 0 && view.getUint32(end, true) !== 0x06054b50) end--;
    if (end < 0) throw new Error("this is not a ZIP file");
    let at = view.getUint32(end + 16, true);
    for (let left = view.getUint16(end + 10, true); left > 0; left--) {
      if (view.getUint32(at, true) !== 0x02014b50) throw new Error("the ZIP file is damaged");
      const method = view.getUint16(at + 10, true), packed = view.getUint32(at + 20, true), size = view.getUint32(at + 24, true);
      const nameLength = view.getUint16(at + 28, true), local = view.getUint32(at + 42, true);
      const name = new TextDecoder().decode(bytes.subarray(at + 46, at + 46 + nameLength));
      at += 46 + nameLength + view.getUint16(at + 30, true) + view.getUint16(at + 32, true);
      if (name.endsWith("/") || size > 1 << 20) continue;  // folders, and files too big to be part of a save
      const start = local + 30 + view.getUint16(local + 26, true) + view.getUint16(local + 28, true);
      let data = bytes.slice(start, start + packed);
      if (method === 8) data = new Uint8Array(await new Response(new Blob([data]).stream().pipeThrough(new DecompressionStream("deflate-raw"))).arrayBuffer());
      else if (method !== 0) throw new Error(`${name} uses an unsupported compression method`);
      files.push({ name, data });
    }
    return files;
  }

  /** The files of our save in a backup, whatever folder they are in: name -> bytes. */
  async function filesOfSave(buffer) {
    const found = new Map();
    for (const { name, data } of await readZip(buffer)) {
      const [folder, file] = name.replaceAll("\\", "/").toUpperCase().split("/").slice(-2);
      if (folder === FOLDER && [FILE, "PARAM.SFO", "ICON0.PNG"].includes(file)) found.set(file, data);
    }
    if (!found.has(FILE)) throw new Error("no Smart Bomb save in that file");
    summarizeSave(found.get(FILE), Date.now());
    return found;
  }

  return { FOLDER, FILE, nameHash, md5, sha256Hex, summarizeSave, computeDelta, renderCard, describe, makeZip, readZip, filesOfSave };
})();
if (typeof module !== "undefined") module.exports = Saves;

// How hell2k's memory_card.js, which syncs a save between two devices, works for this game.
if (typeof window !== "undefined") window.Hell2kMemoryCardConfig = {
  name: "bomb2k5",
  saveDir: `/bomb2k5/ms0/PSP/SAVEDATA/${Saves.FOLDER}`,
  saveFile: Saves.FILE,
  relayUrl: document.documentElement.dataset.relayUrl,
  parser: Saves,
  computeDelta: Saves.computeDelta,
  renderCard: Saves.renderCard,
  describeBackup: Saves.describe,
  onSaveReceived: () => window.PageStorage.protect(),
};
