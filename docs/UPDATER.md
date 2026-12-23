# The BMAmiga Updater

BMAmiga can update itself from a release zip. It never checks for,
downloads or installs anything on its own: you start every update.

Updating needs a BMAmiga version that includes the updater. It can install
any official release zip, including releases from before the updater (see
[Older versions](#older-versions)).

## Starting an update

### With the web UI

1. Open the web UI and choose **Update**. It shows the installed version and
   the latest stable and pre-release versions on GitHub.
2. Click **Download** next to the one you want. Your browser saves the zip.
3. Drop the zip onto the page (or click the box and choose it). The page
   checks that it is a complete, official BMAmiga release that matches
   GitHub, and that it fits on the card, then copies it to the card as
   `bmamiga-update.zip`.
4. Click **Reboot to update**, or reboot whenever it suits you.

The page recognises official releases from GitHub, and from a list built
into BMAmiga, which also covers pre-releases no longer on GitHub and works
when GitHub can't be reached. If the zip doesn't match an official release
(for example a test build), the page warns you, and you upload it with
**Upload anyway, at my own risk**. Installing such a zip is at your own risk.

Only the page talks to GitHub (your browser fetches the release list);
BMAmiga itself never connects to GitHub.

### By copying the file yourself

Copy the release zip to the top folder of the SD card and rename it to
`bmamiga-update.zip`. Then start BMAmiga.

## The update screen

When BMAmiga starts and finds `bmamiga-update.zip`, it shows the
**BMAmiga UPDATE** screen (or **DOWNGRADE** for an older version, **REPAIR**
for the same version) before the Amiga starts. It lists every file that
differs from the new version:

| Label | Meaning | Default |
| --- | --- | --- |
| **Update** | A file from an earlier release that you haven't changed | Replace |
| **New** | A file the new version adds | Add |
| **Changed** | A file you changed (it matches no release) | Keep |

Use Up/Down (keyboard, gamepad or joystick) to move and hold either direction to
repeat. Use Return, Space, Fire or the gamepad's A button to switch a file
between Replace and Keep. A group heading switches the whole group.
The Pi 4's `start4.elf` and `fixup4.dat` always switch together. Replacing
`config.txt` or `cmdline.txt` loses your changes to it; the settings saved
from the menu are in `bmamiga.cfg`, which is never
replaced.

Then choose:

- **Update now and reboot**: after a confirmation, the chosen files are
  unpacked and checked, the originals are moved to `/backup`, the new files
  are moved into place, and BMAmiga restarts on the new version.
- **Not now**: nothing changes; the Amiga starts, and the screen appears
  again next time.
- **Skip this update**: renames the file to `bmamiga-update.zip.skipped`
  so it isn't offered again.

Your own files (`bmamiga.cfg`, `bmamiga.uae`, `wpa_supplicant.conf`,
`profiles/`, Kickstart ROMs, disk images, saves, screen captures, ...) are
never touched.

## Older versions

Release zips from before the updater have no `bmamiga-manifest.txt`.
BMAmiga recognises them from the card's own `bmamiga-manifest.txt`, which
lists every earlier release, so you can go back to any official release the
same way: download it from the
[GitHub releases page](https://github.com/jhonnaker1/bmamiga/releases) and use
it as `bmamiga-update.zip`. The card needs its `bmamiga-manifest.txt`,
which every install or update with the updater puts there.

These versions don't include the updater, so after installing one you can't
use the updater again: to update, copy a newer release to the card by hand,
as described in [INSTALLATION.md](INSTALLATION.md#upgrading). The web UI
warns about this when you drop such a zip and after it is uploaded, and the
update screen asks you to **Continue** before it lists the files.

## Backups

- Original kernels are kept in `/backup/kernel/v<old version>/`, for every
  version you update from.
- Every other file that was replaced is kept in `/backup/v<old version>/`.
  Only the most recent of these folders is kept.
- `/backup/v<old version>/update-report.txt` lists what was replaced, added
  and kept. The web UI's Update page shows it too.

To go back by hand, put the card in a computer and follow
`/backup/v<old version>/RESTORE.txt`: copy that folder's files, and the
matching `/backup/kernel/v<old version>/` kernels, back to the top of the
card.

## If the power goes off

- While the screen says *Checking* or *Extracting*, nothing on the card has
  changed yet. The update screen comes back next time.
- While it says *Installing*, BMAmiga finishes the update on the next start
  and then restarts.
- Don't switch off during an update. If the card no longer starts, restore
  the backup by hand as described above.
