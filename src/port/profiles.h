/*
 * profiles.h - profiles: more than one Amiga on the card (profiles.c).
 *
 * This file is part of BMAmiga, a bare metal Amiga emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMAMIGA_PROFILES_H_
#define BMAMIGA_PROFILES_H_

#include <stddef.h>

#define PROFILE_MAIN "main"
#define PROFILE_ID_MAX 32
#define PROFILE_NAME_MAX 32
#define PROFILES_MAX 64

struct bmamiga_profile {
	char id[PROFILE_ID_MAX + 1];      /* its folder in profiles/, or "main" */
	char name[PROFILE_NAME_MAX + 1];
};

/* What a profile sets up. */
#define PROFILE_DISKS_MAX 9
#define PROFILE_TAGS_MAX 6
struct bmamiga_profile_summary {
	const char *machine;
	int tags;
	char tag[PROFILE_TAGS_MAX][24];   /* "JIT", "RTG 64M" */
	int disks;
	struct {
		char drive[8];                /* "DF0:" */
		char image[128];              /* its name, without the folder */
	} disk[PROFILE_DISKS_MAX];
};

/* The settings, in place of host_option() and the others (host.h): the
   Amiga's own (model, memory, drives, ...) are the running profile's, all
   the others bmamiga.cfg's. */
const char *bmamiga_option(const char *name, const char *default_value);
int bmamiga_option_int(const char *name, int default_value);
/* Changes a setting and saves it. FALSE if it can't be. */
int bmamiga_option_save(const char *name, const char *value);
/* The running profile's bmamiga.uae. */
void bmamiga_uae_path(char *path, size_t size);

/* At boot, before any of the settings are used: the profile to start with. */
void bmamiga_profiles_start(void);
/* Something to tell about it ("" if not): the one chosen couldn't be used. */
const char *bmamiga_profiles_message(void);

const struct bmamiga_profile *bmamiga_profile_running(void);
/* Main, then the others by name. Returns how many. */
int bmamiga_profiles_list(struct bmamiga_profile list[PROFILES_MAX]);
void bmamiga_profile_summary(const char *id, struct bmamiga_profile_summary *s);

/* Each FALSE if it can't be done, with the reason in WHY. */

/* ID's Amiga is the one from the next reboot, which is the caller's to ask
   for (bmamiga_request_power()). */
int bmamiga_profile_switch(const char *id, char *why, size_t size);
/* A new profile with the settings as they are, which the Amiga goes on
   running as. */
int bmamiga_profile_create(const char *name, char *why, size_t size);
int bmamiga_profile_rename(const char *id, const char *name, char *why, size_t size);
int bmamiga_profile_delete(const char *id, char *why, size_t size);

#endif /* BMAMIGA_PROFILES_H_ */
