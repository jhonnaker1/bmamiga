//
// media.js
//
// The disks in the Amiga's drives (GET /api/media): the dashboard's Disks
// card, and putting a disk image from the Files page in a drive. From BMNeXT.
//
// This file is part of BMAmiga, a bare metal Amiga emulator for the
// Raspberry Pi. See LICENSE for licensing details.
//

import { $ } from "./util.js";
import * as api from "./api.js";
import { diskKind } from "./machine.js";
import { popupConfirm } from "./popup-dialog.js";

const KINDS = { floppy: "floppy", hd: "hard drive", cd: "CD" };

let drives = [];

// Asks which drives there are. On failure the last answer stays.
export async function loadDrivesInUse() {
  drives = (await api.getMedia()).drives;
}

const fileName = (path) => path.slice(path.lastIndexOf("/") + 1);

const RESET_WARNING = "The Amiga is hard reset for it: let it finish writing " +
  "to its disks first, and save your work.";

// ---- the Disks card ----

function message(text, isErr = false) {
  $("action-msg").className = isErr ? "msg err" : "msg";
  $("action-msg").textContent = text;
}

async function eject(d, button) {
  if (d.kind === "hd" && !(await popupConfirm({
    title: "Take out " + d.name + "?",
    text: "The Amiga goes on without its hard drive " + fileName(d.image) + ". " + RESET_WARNING,
    ok: "Take out and reset",
    danger: true,
  }))) return;
  button.disabled = true;
  try {
    await api.ejectDisk(d.id);
    message("Ejected " + fileName(d.image) + ".");
  } catch (e) {
    message("Could not eject " + fileName(d.image) + " — " + e.message, true);
  }
  refreshDisks();
}

// The floppy drives, the CD, and the hard drives there are.
export async function refreshDisks() {
  try {
    await loadDrivesInUse();
  } catch (e) {
    return;   // the status shows that it's offline
  }
  const box = $("d-drives");
  // Not from under a finger or the keyboard when nothing has changed.
  const state = JSON.stringify(drives);
  if (box.dataset.state === state && !box.querySelector(":disabled")) return;
  box.dataset.state = state;
  box.replaceChildren();
  for (const d of drives) {
    if (d.kind === "hd" && !d.inserted) continue;
    const unit = document.createElement("span");
    unit.className = "unit";
    unit.textContent = d.name;
    const img = document.createElement("span");
    img.className = d.inserted ? "img" : "img empty";
    img.textContent = d.inserted ? fileName(d.image) : "(empty)";
    img.title = d.image;
    const kind = document.createElement("span");
    kind.className = "kind";
    kind.textContent = KINDS[d.kind] || "";
    const text = document.createElement("div");
    text.append(img, kind);
    const button = document.createElement("button");
    button.type = "button";
    button.className = "btn";
    button.textContent = d.kind === "hd" ? "Take out" : "Eject";
    button.setAttribute("aria-label", button.textContent + " " + d.name);
    button.style.visibility = d.inserted ? "" : "hidden";
    button.addEventListener("click", () => eject(d, button));
    box.append(unit, text, button);
  }
}

// ---- putting one in, from the Files page ----

async function insert(drive, e, vol, path, show) {
  if (drive.resets && !(await popupConfirm({
    title: "Put " + e.name + " in " + drive.name + "?",
    text: RESET_WARNING,
    ok: "Insert and reset",
  }))) return;
  show("Putting " + e.name + " in " + drive.name + "…");
  try {
    await api.insertDisk(drive.id, vol, path);
    show(e.name + " is in " + drive.name + (drive.resets ? " – the Amiga was hard reset." : ""));
  } catch (err) {
    show("Could not put " + e.name + " in " + drive.name + " — " + err.message, true);
  }
  loadDrivesInUse().catch(() => {});
}

// The Actions of file `e` that put it in a drive. SHOW(text, isErr) tells how
// it went.
export function insertActions(e, vol, path, show) {
  const kind = diskKind((e.name.split(".").pop() || "").toLowerCase());
  if (!kind) return [];
  let fits = drives.filter((d) => d.kind === kind);
  // A hard drive is added, not changed: the first that is free.
  if (kind === "hd") fits = fits.filter((d) => !d.inserted).slice(0, 1);
  return fits.map((d) => ({
    label: (kind === "hd" ? "Add as " : "Insert in ") + (kind === "cd" ? "the CD drive" : d.name),
    run: () => insert(d, e, vol, path, show),
  }));
}
