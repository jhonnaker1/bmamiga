//
// webui_machine.cpp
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
// Modified for BMA800XL from BMC64's src/webui/webui_machine.cpp: the
// Atari 800XL's name, settings file and the file types atari800 can start,
// in place of BMC64's machines.
//
// Modified for BMCoco: the CoCo machine.
//
// Modified for BMAmiga.
//

#include "webui.h"

#if BMC64_WEBUI

#include "webui_machine.h"

#include <stdio.h>

// The disk images each kind of drive takes (src/port/media.c).
extern "C" const char *const bmamiga_floppy_exts[];
extern "C" const char *const bmamiga_hard_exts[];
extern "C" const char *const bmamiga_cd_exts[];

// The machine running (src/port/platform.c).
extern "C" const char *bmamiga_machine_description(void);

namespace {

// What the web UI can start, the Amiga reset after: floppy images (in
// DF0:), hard disk images (as DH0:) and CD images (in the CD drive).
const char *const kRunTypes[] = {
    "adf", "adz", "dms", "ipf", "zip", "hdf", "hdz",
    "iso", "cue", "ccd", "nrg", "mds", "chd", 0,
};

const WebUiMachine kMachine = {
    "/bmamiga.cfg", kRunTypes, bmamiga_floppy_exts, bmamiga_hard_exts,
    bmamiga_cd_exts,
};

// The types as the inside of a JSON list. FALSE if they don't fit.
boolean TypesJson(const char *const *types, char *out, unsigned size) {
  unsigned used = 0;
  for (const char *const *type = types; *type != 0; type++) {
    int n = snprintf(out + used, size - used, "%s\"%s\"", used == 0 ? "" : ",",
                     *type);
    if (n < 0 || (unsigned) n >= size - used) return FALSE;
    used += (unsigned) n;
  }
  out[used] = '\0';
  return TRUE;
}

char Lower(char c) {
  return (c >= 'A' && c <= 'Z') ? (char) (c - 'A' + 'a') : c;
}

}  // namespace

const WebUiMachine *WebUiMachineGet(void) {
  return &kMachine;
}

const char *WebUiMachineName(void) { return bmamiga_machine_description(); }

boolean WebUiMachineCanRun(const char *ext) {
  for (const char *const *type = kMachine.run_types; *type != 0; type++) {
    const char *a = ext;
    const char *b = *type;
    while (*a != '\0' && Lower(*a) == *b) {
      a++;
      b++;
    }
    if (*a == '\0' && *b == '\0') return TRUE;
  }
  return FALSE;
}

int WebUiMachineCapsJson(char *out, unsigned size) {
  char run[128];
  char floppy[64];
  char hard[64];
  char cd[64];
  if (!TypesJson(kMachine.run_types, run, sizeof(run)) ||
      !TypesJson(kMachine.floppy_types, floppy, sizeof(floppy)) ||
      !TypesJson(kMachine.hard_types, hard, sizeof(hard)) ||
      !TypesJson(kMachine.cd_types, cd, sizeof(cd))) {
    return -1;
  }

  int length = snprintf(out, size,
                        "{\"settings\":\"%s\",\"run\":[%s],"
                        "\"disk\":{\"floppy\":[%s],\"hd\":[%s],\"cd\":[%s]}}",
                        kMachine.settings, run, floppy, hard, cd);
  if (length < 0 || (unsigned) length >= size) return -1;
  return length;
}

#endif  // BMC64_WEBUI
