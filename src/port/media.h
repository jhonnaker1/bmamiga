/*
 * media.h - the Amiga's drives and what is in them (media.c).
 *
 * This file is part of BMAmiga, a bare metal Amiga emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMAMIGA_MEDIA_H_
#define BMAMIGA_MEDIA_H_

#include <stddef.h>

#include "bmamiga.h"

/* The drives, by number: DF0: to DF3:, DH0: to DH3: and the CD. */
enum {
	MEDIA_FLOPPY = 0,
	MEDIA_HARD = MEDIA_FLOPPY + BMAMIGA_FLOPPIES,
	MEDIA_CD = MEDIA_HARD + BMAMIGA_HARD_DRIVES,
	MEDIA_DRIVES
};

/* The image types each takes (lower case, NULL at the end). A hard drive can
   be a folder too. */
extern const char *const bmamiga_floppy_exts[];
extern const char *const bmamiga_hard_exts[];
extern const char *const bmamiga_cd_exts[];

struct bmamiga_drive {
	char id[8];          /* "df0" */
	char name[8];        /* "DF0:" */
	const char *kind;    /* "floppy", "hd" or "cd" */
	const char *image;   /* the path, or NULL */
};

void bmamiga_media_get(int drive, struct bmamiga_drive *d);

/* Puts the image PATH in DRIVE, in place of the one there. *RESET is set if
   the Amiga was hard reset for it: a hard drive, or the first disc in the CD
   drive of an Amiga that had none of its own. FALSE if it can't be done, with
   the reason in WHY. */
int bmamiga_media_insert(int drive, const char *path, int *reset, char *why, size_t size);
/* Whether a change of DRIVE hard resets the Amiga. */
int bmamiga_media_resets(int drive);
int bmamiga_media_eject(int drive, int *reset, char *why, size_t size);

#endif /* BMAMIGA_MEDIA_H_ */
