//
// app.js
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
// Modified for BMA800XL from BMC64's src/webui/assets/js/app.js.
//
// Modified for BMCoco.
//
// Entry point: wires the modules together and switches between views.
//
//   api.js        every /api/* call
//   util.js       DOM lookup, formatting, path helpers
//   machine.js    the running machine and what the web UI can do on it
//   dashboard.js  status polling, hardware / storage meters, reboot & reset
//   media.js      disks in the Amiga's drives
//   files.js      SD card file browser
//   screen-captures.js  screen capture list and preview
//   profiles.js   profiles: more than one Amiga on the card
//   popup-dialog.js  questions
//   menu.js       pop-up menu for a file row's Actions button
//   editor.js     overlay editor for config files
//   ../update/    the Update page (release check, upload of bmamiga-update.zip)
//

import { $ } from "./util.js";
import { initDashboard, refreshVolumes, startStatusPolling } from "./dashboard.js";
import { initFiles, loadDir, filesHash, pathFromHash, volFromHash } from "./files.js";
import { initEditor } from "./editor.js";
import { loadMachine } from "./machine.js";
import { refreshDisks } from "./media.js";
import { initProfiles, loadProfiles } from "./profiles.js";
import { initScreenCaptures, showScreenCaptures, hideScreenCaptures } from "./screen-captures.js";
import { initUpdate, showUpdate } from "../update/update.js";
import { UPDATER } from "../update/settings.js";

function route() {
  const hash = location.hash || "#/dashboard";
  const view = hash.startsWith("#/files") ? "files"
             : hash === "#/screen-captures" ? "screen-captures"
             : hash === "#/profiles" ? "profiles"
             : hash === "#/update" && UPDATER.enabled ? "update" : "dashboard";
  $("view-dashboard").hidden = view !== "dashboard";
  $("view-files").hidden = view !== "files";
  $("view-profiles").hidden = view !== "profiles";
  $("view-update").hidden = view !== "update";
  $("view-screen-captures").hidden = view !== "screen-captures";
  if (view !== "screen-captures") hideScreenCaptures();
  $("fb-drop").hidden = view !== "files";

  document.querySelectorAll(".nav-item[data-view]").forEach((el) => {
    el.classList.toggle("active", el.dataset.view === view);
  });

  if (view === "files") {
    loadDir(pathFromHash(), volFromHash());
  } else if (view === "screen-captures") {
    showScreenCaptures();
  } else if (view === "profiles") {
    loadProfiles();
  } else if (view === "update") {
    showUpdate();
  } else {
    refreshVolumes();
    refreshDisks();
  }
}

initDashboard();
initFiles();
initEditor();
initScreenCaptures();
initProfiles();
// The Update page is left out when updater.cfg turns it off.
if (UPDATER.enabled) {
  initUpdate($("view-update"));
} else {
  document.querySelector('.nav-item[data-view="update"]').remove();
}

$("qa-files").addEventListener("click", () => { location.hash = filesHash("/", "SD"); });
window.addEventListener("hashchange", route);

// The file actions depend on the machine, so know it before the first view.
await loadMachine();
route();
startStatusPolling();
