/*
 * media.c - putting disks in the Amiga's drives and taking them out, for the
 * web UI (webjob.c).
 *
 * The drives themselves are platform.c's: a floppy or a CD changes as the
 * Amiga runs, a hard drive at a hard reset. What the menu leaves to whoever
 * is choosing is checked here: that the file is one for that drive, and that
 * it isn't in another already (two drives writing to one image ruin it).
 *
 * The idea and the web UI's side are BMNeXT's.
 *
 * This file is part of BMAmiga, a bare metal Amiga emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "media.h"

const char *const bmamiga_floppy_exts[] = {"adf", "adz", "dms", "ipf", "zip", NULL};
const char *const bmamiga_hard_exts[] = {"hdf", "hdz", NULL};
const char *const bmamiga_cd_exts[] = {"iso", "cue", "ccd", "nrg", "mds", "chd", NULL};

void bmamiga_media_get(int drive, struct bmamiga_drive *d)
{
	memset(d, 0, sizeof *d);
	if (drive < MEDIA_HARD) {
		snprintf(d->id, sizeof d->id, "df%d", drive & 3);
		snprintf(d->name, sizeof d->name, "DF%d:", drive & 3);
		d->kind = "floppy";
		d->image = bmamiga_floppy(drive);
	} else if (drive < MEDIA_CD) {
		snprintf(d->id, sizeof d->id, "dh%d", (drive - MEDIA_HARD) & 3);
		snprintf(d->name, sizeof d->name, "DH%d:", (drive - MEDIA_HARD) & 3);
		d->kind = "hd";
		d->image = bmamiga_hard_drive(drive - MEDIA_HARD);
	} else {
		snprintf(d->id, sizeof d->id, "cd0");
		snprintf(d->name, sizeof d->name, "CD");
		d->kind = "cd";
		d->image = bmamiga_cd();
	}
}

static int has_ext(const char *path, const char *const exts[])
{
	const char *slash = strrchr(path, '/');
	const char *dot = strrchr(slash != NULL ? slash : path, '.');
	int i;
	for (i = 0; dot != NULL && exts[i] != NULL; i++)
		if (strcasecmp(dot + 1, exts[i]) == 0)
			return TRUE;
	return FALSE;
}

/* PATH without the card's own volume, which the web UI names and the menu
   doesn't ("SD:/disks/x.adf", "/disks/x.adf"). */
static const char *on_card(const char *path)
{
	return strncasecmp(path, "SD:/", 4) == 0 ? path + 3 : path;
}

/* Whether PATH can go in DRIVE; if not, WHY says so. */
static int usable(int drive, const char *path, char *why, size_t size)
{
	const char *const *exts = drive < MEDIA_HARD ? bmamiga_floppy_exts
	                          : drive < MEDIA_CD ? bmamiga_hard_exts : bmamiga_cd_exts;
	int hard = drive >= MEDIA_HARD && drive < MEDIA_CD, other;
	struct stat st;
	if (stat(path, &st) != 0) {
		snprintf(why, size, "The disk image can't be read.");
		return FALSE;
	}
	if (S_ISDIR(st.st_mode)) {
		if (!hard) {
			snprintf(why, size, "Only a hard drive can be a folder.");
			return FALSE;
		}
	} else if (!has_ext(path, exts)) {
		snprintf(why, size, "Not a disk image for that drive.");
		return FALSE;
	} else if (st.st_size == 0) {
		snprintf(why, size, "The disk image is empty.");
		return FALSE;
	}
	for (other = 0; other < MEDIA_DRIVES; other++) {
		struct bmamiga_drive d;
		bmamiga_media_get(other, &d);
		if (other != drive && d.image != NULL && strcasecmp(on_card(d.image), on_card(path)) == 0) {
			snprintf(why, size, "It is already in %s", d.name);
			return FALSE;
		}
	}
	return TRUE;
}

int bmamiga_media_resets(int drive)
{
	/* As in the menu: a CD32's or CDTV's drive takes a disc at once, the
	   others' is there from a hard reset. */
	return (drive >= MEDIA_HARD && drive < MEDIA_CD)
	       || (drive == MEDIA_CD && !bmamiga_model_has_cd() && bmamiga_cd() == NULL);
}

int bmamiga_media_insert(int drive, const char *path, int *reset, char *why, size_t size)
{
	*reset = FALSE;
	if (drive < 0 || drive >= MEDIA_DRIVES) {
		snprintf(why, size, "There is no such drive.");
		return FALSE;
	}
	/* The settings' longest (src/options.h). */
	if (strlen(path) >= 256) {
		snprintf(why, size, "The disk image's path is too long.");
		return FALSE;
	}
	if (!usable(drive, path, why, size))
		return FALSE;
	*reset = bmamiga_media_resets(drive);
	if (drive < MEDIA_HARD) {
		if (!bmamiga_insert_floppy(drive, path)) {
			bmamiga_eject_floppy(drive);
			snprintf(why, size, "The disk image can't be used.");
			return FALSE;
		}
	} else if (drive < MEDIA_CD) {
		bmamiga_set_hard_drive(drive - MEDIA_HARD, path);
	} else {
		bmamiga_set_cd(path);
	}
	if (*reset)
		bmamiga_hard_reset();
	return TRUE;
}

int bmamiga_media_eject(int drive, int *reset, char *why, size_t size)
{
	struct bmamiga_drive d;
	*reset = FALSE;
	if (drive < 0 || drive >= MEDIA_DRIVES) {
		snprintf(why, size, "There is no such drive.");
		return FALSE;
	}
	bmamiga_media_get(drive, &d);
	if (d.image == NULL) {
		snprintf(why, size, "There is no disk in it.");
		return FALSE;
	}
	if (drive < MEDIA_HARD) {
		bmamiga_eject_floppy(drive);
	} else if (drive < MEDIA_CD) {
		bmamiga_set_hard_drive(drive - MEDIA_HARD, NULL);
		*reset = TRUE;
		bmamiga_hard_reset();
	} else {
		bmamiga_set_cd(NULL);
	}
	return TRUE;
}
