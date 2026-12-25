// SPDX-License-Identifier: MIT
// Asks the browser not to delete this site's data by itself when disk space runs low.
// Adapted from hell2k's web/scripts/storage.js. The permission covers the whole origin: saves, settings, the ISO if
// kept, and every other site of the same owner. It never stops the player from clearing the site's data by hand.
"use strict";

const STORAGE_ASKED = "bomb2k5-storage-asked";  // for this visit: the page reloads after some imports
const STORAGE_TEXT = {
  "protected": "Protected: the browser will not delete your saves by itself. Clearing this site's data deletes them anyway.",
  "not protected": "Not protected: the browser may delete your saves when space runs low, so export a ZIP backup. Clearing this site's data deletes them too.",
  "unsupported": "Not protected: this browser cannot promise to keep your saves, so export a ZIP backup. Clearing this site's data deletes them too.",
};

function makePageStorage(manager, visit, show) {
  let state = "unknown";
  let asked = false;
  const set = (next) => { state = next; show(STORAGE_TEXT[next]); };

  /** Only looks, so the page may call it while it loads. */
  async function refresh() {
    try {
      if (!manager?.persisted || !manager.persist) set("unsupported");
      else set(await manager.persisted() ? "protected" : "not protected");
    } catch { set("unsupported"); }
  }
  function firstTime() {
    try { asked ||= visit().getItem(STORAGE_ASKED) !== null; } catch { /* storage is off: remember here only */ }
    if (asked) return false;
    asked = true;
    try { visit().setItem(STORAGE_ASKED, "1"); } catch { /* the same */ }
    return true;
  }
  /** After an action of the player: Firefox opens a question. Never throws, and asks once per visit. */
  async function protect() {
    await refresh();
    if (state !== "not protected" || !firstTime()) return;
    try {
      if (await manager.persist()) set("protected");
    } catch (e) { console.warn("[storage] the browser did not take the request:", e); }
  }
  return { protect, refresh, state: () => state };
}

if (typeof module !== "undefined") module.exports = { makePageStorage, STORAGE_ASKED };  // for the tests
if (typeof window !== "undefined") window.PageStorage = makePageStorage(navigator.storage, () => sessionStorage, (text) => {
  document.getElementById("storage-status").textContent = text;
});
