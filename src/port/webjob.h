/*
 * webjob.h - what the web UI asks of the emulator, with an answer
 * (webjob.c).
 *
 * This file is part of BMAmiga, a bare metal Amiga emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMAMIGA_WEBJOB_H_
#define BMAMIGA_WEBJOB_H_

#ifdef __cplusplus
extern "C" {
#endif

enum bmamiga_job {
	/* Answered with JSON; also while a menu is open. */
	JOB_MEDIA_LIST,
	JOB_PROFILE_LIST,
	/* The drive ("df0" to "df3", "dh0" to "dh3", "cd0") and, to insert, the
	   image's path. */
	JOB_INSERT,
	JOB_EJECT,
	/* The profile's id (its name, to make one), and the new name. */
	JOB_PROFILE_SWITCH,
	JOB_PROFILE_CREATE,
	JOB_PROFILE_RENAME,
	JOB_PROFILE_DELETE
};

/* For the web UI, on its core. Asks for JOB: FALSE if an earlier one isn't
   finished. */
int bmamiga_job_request(enum bmamiga_job job, const char *a, const char *b);
/* 0 until it is done, then the HTTP status, with the answer in *TEXT until
   bmamiga_job_release(). GIVE_UP: 504 if it isn't done (nothing to release). */
int bmamiga_job_result(const char **text, int give_up);
/* After an answer of 202 the Pi reboots: release it once that is sent. */
void bmamiga_job_release(void);

/* For the emulator. Does the job waiting, if it is one for now. */
enum bmamiga_job_when {
	JOBS_RUNNING,    /* between two of the Amiga's frames */
	JOBS_MENU,       /* a menu is open: only the lists */
	JOBS_STOPPED     /* Amiberry didn't start */
};
void bmamiga_do_jobs(enum bmamiga_job_when when);
/* One is waiting that the menu has to close for. */
int bmamiga_job_pending(void);

#ifdef __cplusplus
}
#endif

#endif
