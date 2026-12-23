//
// files.js
//
// BMC64 - A bare metal Commodore emulator for Raspberry Pi
// Copyright (C) 2026 aminch <https://github.com/aminch>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
//
// Modified for BMA800XL from BMC64's src/webui/assets/js/files.js: without
// BASIC programs and profiles.
//
// Modified for BMCoco.
//
// Modified for BMAmiga.
//
// Files view: browse the SD card, upload, download, rename, delete, create
// folders, autostart, and open the config-file editor. Each row has one
// "Actions" button that opens a menu of what applies to that entry;
// clicking the name does the most common one (open a folder, run, edit).
//

import { $, fmtBytes, normPath, parentPath } from "./util.js";
import * as api from "./api.js";
import { openEditor } from "./editor.js";
import { toggleMenu } from "./menu.js";
import { canRun } from "./machine.js";
import { insertActions, loadDrivesInUse } from "./media.js";

// current location (set by loadDir); "SD" is the card, "SD2" its second
// partition (if it has one), "USB" to "USB3" the USB sticks plugged in
const CARD = "SD";
let fbVol = CARD;
let fbVolumes = []; // the device's volumes, when it has more than one
let fbPath = "/";
let fbNames = new Set(); // file names in the current folder (for overwrite checks)

const FILE_ICONS = {
  dsk: "▣", vdk: "▣", jvc: "▣", os9: "▣", dmk: "▣", ide: "▣", vhd: "▣", img: "▣",
  cas: "▤", c10: "▤", k7: "▤", wav: "▤",
  ccc: "▦", rom: "▦",
  bin: "▶", hex: "▶", s19: "▶", bas: "▶",
  txt: "≣", zip: "▤",
};

const extOf = (name) => (name.split(".").pop() || "").toLowerCase();

// Types this machine's Autostart accepts (the device says which).
function isRunnable(name) {
  return canRun(extOf(name));
}

// A floppy image goes in DF0:, a hard disk image is DH0:, a CD image goes
// in the CD drive; then the Amiga is reset.
const runVerb = (name) => {
  const ext = extOf(name);
  if (["hdf", "hdz"].includes(ext)) return "Start as DH0:";
  if (["iso", "cue", "ccd", "nrg", "mds", "chd"].includes(ext)) return "Start from CD";
  return "Start in DF0:";
};

function fileIcon(name, isDir) {
  if (isDir) return "▸";
  const ext = (name.split(".").pop() || "").toLowerCase();
  return FILE_ICONS[ext] || "•";
}

// "#/files/disks" on the card, "#/files:SD2/hd" on another volume.
export function filesHash(path, vol = fbVol) {
  path = normPath(path);
  const base = vol && vol !== CARD ? "#/files:" + encodeURIComponent(vol) : "#/files";
  if (path === "/") return base;
  return base + path.split("/").map(encodeURIComponent).join("/");
}

// The hash after "#/files", without its volume.
function hashRest() {
  let raw = (location.hash || "").slice("#/files".length);
  if (raw.startsWith(":")) {
    const slash = raw.indexOf("/");
    raw = slash < 0 ? "" : raw.slice(slash);
  }
  return raw;
}

export function volFromHash() {
  const raw = (location.hash || "").slice("#/files".length);
  if (!raw.startsWith(":")) return CARD;
  const slash = raw.indexOf("/");
  try {
    return decodeURIComponent(slash < 0 ? raw.slice(1) : raw.slice(1, slash)) || CARD;
  } catch (e) {
    return CARD;
  }
}

export function pathFromHash() {
  const raw = hashRest();
  if (!raw) return "/";
  try {
    return normPath(raw.split("/").map(decodeURIComponent).join("/"));
  } catch (e) {
    return "/";
  }
}

function renderCrumbs(vol, path) {
  const box = $("fb-crumbs");
  box.textContent = "";
  // With a second partition, each volume's top, to go between them.
  const vols = fbVolumes.length > 1 ? fbVolumes : [vol || CARD];
  vols.forEach((v, i) => {
    if (i > 0) {
      const bar = document.createElement("span");
      bar.className = "sep";
      bar.textContent = " | ";
      box.appendChild(bar);
    }
    const root = document.createElement("a");
    root.href = filesHash("/", v);
    root.textContent = v + ":";
    if (v === vol) root.className = "cur-vol";
    box.appendChild(root);
  });

  const parts = normPath(path).split("/").filter(Boolean);
  let acc = "";
  parts.forEach((seg, i) => {
    acc += "/" + seg;
    const sep = document.createElement("span");
    sep.className = "sep";
    sep.textContent = "/";
    box.appendChild(sep);
    if (i === parts.length - 1) {
      const cur = document.createElement("span");
      cur.className = "cur";
      cur.textContent = seg;
      box.appendChild(cur);
    } else {
      const a = document.createElement("a");
      a.href = filesHash(acc);
      a.textContent = seg;
      box.appendChild(a);
    }
  });
}

// A file name that acts as a link running `action` when clicked.
function nameLink(name, title, action) {
  const a = document.createElement("a");
  a.href = "#";
  a.title = title;
  a.textContent = name;
  a.addEventListener("click", (ev) => {
    ev.preventDefault();
    action();
  });
  return a;
}

// The entries of a row's Actions menu; empty when nothing applies (the
// device marks its own config files and /firmware as protected).
function rowActions(e, path) {
  const items = [];
  if (!e.dir && isRunnable(e.name)) {
    items.push({ label: runVerb(e.name), run: () => runFile(path, e.name) });
  }
  if (!e.dir) {
    items.push(...insertActions(e, fbVol, path, showStatus));
  }
  if (!e.dir && e.edit) {
    items.push({ label: "Edit…", run: () => editFile(path, e.name) });
  }
  if (!e.dir) {
    items.push({ label: "Download", href: api.downloadUrl(fbVol, path) });
  }
  if (!e.protected) {
    items.push({ label: "Rename…", run: () => renameEntry(path, e.name) });
    items.push({ label: "Delete", danger: true,
                 run: () => deleteEntry(path, e.name, e.dir) });
  }
  return items;
}

function actionsButton(e, path) {
  if (!rowActions(e, path).length) return null;
  const b = document.createElement("button");
  b.className = "btn act-btn";
  b.textContent = "Actions ▾";
  b.title = "Actions for " + e.name;
  b.setAttribute("aria-haspopup", "menu");
  b.setAttribute("aria-expanded", "false");
  b.addEventListener("click", () => toggleMenu(b, rowActions(e, path)));
  return b;
}

// "YYYY-MM-DDTHH:MM:SS" -> "YYYY-MM-DD HH:MM" (the phone layout has no
// room for the seconds).
const shortTime = (mtime) => mtime.slice(0, 16).replace("T", " ");

export async function loadDir(path, vol = fbVol) {
  path = normPath(path);
  // Asked again at a volume's top, as USB sticks come and go.
  if (!fbVolumes.length || path === "/") {
    try {
      fbVolumes = ((await api.getVolumes()).volumes || []).map((v) => v.id);
    } catch (e) {
      fbVolumes = [];
    }
  }
  $("fb-up").disabled = path === "/";
  $("fb-status").className = "msg";
  $("fb-status").textContent = "Loading…";
  $("fb-rows").textContent = "";
  await loadDrivesInUse().catch(() => {});   // for the Actions menus

  let data;
  try {
    data = await api.listDir(path, vol);
  } catch (e) {
    $("fb-status").className = "msg err";
    $("fb-status").textContent = "Could not list " + path + " — " + e.message;
    return;
  }

  const listed = data.vol || vol || CARD;
  fbVol = listed;
  fbPath = data.path || path;
  renderCrumbs(listed, fbPath);
  $("fb-drop-dest").textContent = (fbVol !== CARD ? fbVol + ":" : "") + fbPath;

  const entries = (data.entries || []).slice().sort((a, b) => {
    if (!!a.dir !== !!b.dir) return a.dir ? -1 : 1;
    return a.name.toLowerCase().localeCompare(b.name.toLowerCase());
  });
  fbNames = new Set(entries.filter((e) => !e.dir).map((e) => e.name));

  const tbody = $("fb-rows");
  const frag = document.createDocumentFragment();
  for (const e of entries) {
    const childPath = normPath(path + "/" + e.name);
    const tr = document.createElement("tr");

    const tdName = document.createElement("td");
    const wrap = document.createElement("span");
    wrap.className = "fname";
    const ic = document.createElement("span");
    ic.className = "ic " + (e.dir ? "dir" : "file");
    ic.textContent = fileIcon(e.name, e.dir);
    wrap.appendChild(ic);
    let nm;
    if (e.dir) {
      nm = document.createElement("a");
      nm.href = filesHash(childPath);
      nm.textContent = e.name;
    } else if (isRunnable(e.name)) {
      nm = nameLink(e.name, runVerb(e.name) + " " + e.name,
                    () => runFile(childPath, e.name));
    } else if (e.edit) {
      nm = nameLink(e.name, "Edit " + e.name,
                    () => editFile(childPath, e.name));
    } else {
      nm = document.createElement("span");
      nm.textContent = e.name;
    }
    nm.classList.add("nm");
    wrap.appendChild(nm);
    tdName.appendChild(wrap);

    // Size and date sit under the name on a phone, where their own columns
    // are hidden.
    const meta = [e.dir ? "" : fmtBytes(e.size),
                  e.mtime ? shortTime(e.mtime) : ""].filter(Boolean).join(" · ");
    if (meta) {
      const sub = document.createElement("div");
      sub.className = "fmeta";
      sub.textContent = meta;
      tdName.appendChild(sub);
    }

    const tdSize = document.createElement("td");
    tdSize.className = "col-size";
    tdSize.textContent = e.dir ? "—" : fmtBytes(e.size);

    const tdMod = document.createElement("td");
    tdMod.className = "col-mod";
    tdMod.textContent = e.mtime ? e.mtime.replace("T", " ") : "";

    const tdAct = document.createElement("td");
    tdAct.className = "col-act";
    const actions = actionsButton(e, childPath);
    if (actions) tdAct.appendChild(actions);

    tr.append(tdName, tdSize, tdMod, tdAct);
    frag.appendChild(tr);
  }
  tbody.appendChild(frag);

  if (!entries.length) {
    $("fb-status").textContent = "Empty folder.";
  } else if (data.truncated) {
    $("fb-status").textContent = entries.length + " entries (list truncated).";
  } else {
    $("fb-status").textContent = entries.length + " item" + (entries.length === 1 ? "" : "s") + ".";
  }
}

// ---- run (autostart) ----

async function runFile(path, name) {
  $("fb-status").className = "msg";
  $("fb-status").textContent = "Starting " + name + "…";
  try {
    await api.autostart(fbVol, path);
  } catch (e) {
    $("fb-status").className = "msg err";
    $("fb-status").textContent = "Could not start " + name + " — " + e.message;
    return;
  }
  $("fb-status").textContent = "Started " + name + ".";
}

// ---- edit ----

async function editFile(path, name) {
  const result = await openEditor({ vol: fbVol, path, name });
  if (!result.saved) return;
  if (result.rebooting) {
    $("fb-status").className = "msg";
    $("fb-status").textContent = "Saved " + name + ". BMAmiga is rebooting.";
    return;
  }
  await loadDir(fbPath);
  $("fb-status").textContent =
    "Saved " + name + ". Changes take effect after the next reboot.";
}

// ---- delete ----

async function deleteEntry(path, name, isDir) {
  const question = isDir
    ? "Delete the folder “" + name + "” and everything in it?\n\n" +
      "Detach any disk image inside it first. This cannot be undone."
    : "Delete “" + name + "”?\n\nThis cannot be undone.";
  if (!confirm(question)) return;
  $("fb-status").className = "msg";
  $("fb-status").textContent = "Deleting " + name + "…";
  try {
    await api.deleteFile(fbVol, path, { recursive: isDir });
  } catch (e) {
    $("fb-status").className = "msg err";
    $("fb-status").textContent = "Could not delete " + name + " — " + e.message;
    return;
  }
  loadDir(fbPath);
}

// ---- new folder / rename ----

// A folder or file name is one path segment; the device checks the rest.
const hasSlash = (name) => /[\/\\]/.test(name);

function showStatus(text, isErr = false) {
  $("fb-status").className = isErr ? "msg err" : "msg";
  $("fb-status").textContent = text;
}

const showError = (text) => showStatus(text, true);

async function makeFolder() {
  const input = prompt("New folder name:");
  if (input === null) return;
  const name = input.trim();
  if (!name) return;
  if (hasSlash(name) || /^\.+$/.test(name)) {
    showError("“" + name + "” is not a valid folder name.");
    return;
  }
  $("fb-status").className = "msg";
  $("fb-status").textContent = "Creating " + name + "…";
  try {
    await api.makeDir(fbVol, normPath(fbPath + "/" + name));
  } catch (e) {
    showError("Could not create " + name + " — " + e.message);
    return;
  }
  await loadDir(fbPath);
  $("fb-status").textContent = "Created folder " + name + ".";
}

async function renameEntry(path, name) {
  const input = prompt("Rename “" + name + "” to:", name);
  if (input === null) return;
  const newName = input.trim();
  if (!newName || newName === name) return;
  if (hasSlash(newName) || /^\.+$/.test(newName)) {
    showError("“" + newName + "” is not a valid name.");
    return;
  }
  $("fb-status").className = "msg";
  $("fb-status").textContent = "Renaming " + name + "…";
  try {
    await api.renameEntry(fbVol, path, newName);
  } catch (e) {
    showError("Could not rename " + name + " — " + e.message);
    return;
  }
  await loadDir(fbPath);
  $("fb-status").textContent = "Renamed " + name + " to " + newName + ".";
}

// ---- upload ----

function uploadOne(file, overwrite) {
  return api.upload(fbVol, normPath(fbPath + "/" + file.name), file, {
    overwrite,
    onProgress: (frac) => {
      $("fb-status").textContent =
        "Uploading " + file.name + " — " + Math.round(frac * 100) + "%";
    },
  });
}

// Returns "ok" or "skipped"; throws on real failure.
async function uploadWithRetry(file, overwrite) {
  try {
    await uploadOne(file, overwrite);
    return "ok";
  } catch (e) {
    if (e.conflict && !overwrite) {
      if (!confirm("“" + file.name + "” already exists here. Overwrite it?")) {
        return "skipped";
      }
      await uploadOne(file, true);
      return "ok";
    }
    throw e;
  }
}

// Disables both ways in (the Upload… button and the sidebar drop zone)
// while an upload runs.
let uploading = false;

function setUploading(busy) {
  uploading = busy;
  $("fb-upload").disabled = busy;
  $("fb-drop-file").disabled = busy;
  $("fb-upload-btn").classList.toggle("disabled", busy);
  $("fb-drop").classList.toggle("disabled", busy);
  $("fb-upload").value = "";
  $("fb-drop-file").value = "";
}

async function uploadFiles(fileList) {
  const files = Array.from(fileList || []);
  if (!files.length || uploading) return;

  const clashes = files.filter((f) => fbNames.has(f.name));
  if (clashes.length && !confirm(
      "These file" + (clashes.length === 1 ? "" : "s") +
      " already exist here and will be overwritten:\n\n" +
      clashes.map((f) => f.name).join("\n") + "\n\nContinue?")) {
    $("fb-upload").value = "";
    $("fb-drop-file").value = "";
    return;
  }
  const overwriteNames = new Set(clashes.map((f) => f.name));

  setUploading(true);
  $("fb-status").className = "msg";
  let done = 0;
  let skipped = 0;
  for (const f of files) {
    try {
      const result = await uploadWithRetry(f, overwriteNames.has(f.name));
      if (result === "skipped") skipped++;
      else done++;
    } catch (e) {
      $("fb-status").className = "msg err";
      $("fb-status").textContent = "Upload of " + f.name + " failed — " + e.message;
      break;
    }
  }
  setUploading(false);
  if (done + skipped === files.length) {
    let msg = "Uploaded " + done + " file" + (done === 1 ? "" : "s") + ".";
    if (skipped) msg += " Skipped " + skipped + " (not overwritten).";
    $("fb-status").textContent = msg;
  }
  loadDir(fbPath);
}

export function initFiles() {
  $("fb-up").addEventListener("click", () => {
    location.hash = filesHash(parentPath(pathFromHash()));
  });
  $("fb-refresh").addEventListener("click", () => loadDir(pathFromHash()));
  $("fb-mkdir").addEventListener("click", makeFolder);
  $("fb-upload").addEventListener("change", (e) => uploadFiles(e.target.files));
  $("fb-drop-file").addEventListener("change", (e) => uploadFiles(e.target.files));

  dropTarget($("fb-drop"));
  dropTarget($("fb-card"));
}

// Files dropped on `el` upload to the current folder. Only file drags are
// taken, so dragging text around the page doesn't light it up.
function dropTarget(el) {
  const isFiles = (e) => Array.from(e.dataTransfer.types || []).includes("Files");
  el.addEventListener("dragover", (e) => {
    if (!isFiles(e)) return;
    e.preventDefault();
    el.classList.add("over");
  });
  // dragleave also fires when moving onto a child; ignore that.
  el.addEventListener("dragleave", (e) => {
    if (!el.contains(e.relatedTarget)) el.classList.remove("over");
  });
  el.addEventListener("drop", (e) => {
    if (!isFiles(e)) return;
    e.preventDefault();
    el.classList.remove("over");
    uploadFiles(droppedFiles(e.dataTransfer));
  });
}

// Folders can't be uploaded; a dropped one shows up as a bogus empty file, so
// leave it out.
function droppedFiles(dt) {
  const items = Array.from(dt.items || []);
  if (!items.length || !items[0].webkitGetAsEntry) return dt.files;
  const files = [];
  let folders = 0;
  for (const item of items) {
    if (item.kind !== "file") continue;
    const entry = item.webkitGetAsEntry();
    if (entry && entry.isDirectory) { folders++; continue; }
    const f = item.getAsFile();
    if (f) files.push(f);
  }
  if (folders) {
    $("fb-status").className = "msg err";
    $("fb-status").textContent = "Folders can't be uploaded — skipped " + folders + ".";
  }
  return files;
}
