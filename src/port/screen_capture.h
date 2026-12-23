/*
 * screen_capture.h - PNG captures of the Amiga's screen (screen_capture.c).
 *
 * The request functions for the web UI are from BMA800XL's
 * screen_capture_request.h, through BMNeXT.
 *
 * This file is part of BMAmiga, a bare metal Amiga emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMAMIGA_SCREEN_CAPTURE_H_
#define BMAMIGA_SCREEN_CAPTURE_H_

#include <stddef.h>

/* "000001-a1200.png", with the model's name. */
#define BMAMIGA_CAPTURE_NUMBER_WIDTH 6
#define BMAMIGA_CAPTURE_NUMBER_MAX 999999U
#define BMAMIGA_CAPTURE_LABEL_MAX 40
#define BMAMIGA_CAPTURE_FILENAME_MAX \
	(BMAMIGA_CAPTURE_NUMBER_WIDTH + 1 + BMAMIGA_CAPTURE_LABEL_MAX + 4)

#ifdef __cplusplus
extern "C" {
#endif

/* The key (Shift+F12): a capture of the next picture. */
void bmamiga_capture_key(void);

/* For core_video() (platform.c): whether the picture now drawn is wanted,
   and if so, where its lines go: SIZE bytes for line Y, red, green and blue
   for each of WIDTH pixels. NULL if there is no memory for it. */
int bmamiga_capture_wanted(void);
unsigned char *bmamiga_capture_line(int width, int height, int y);

/* After each of the Amiga's frames: saves the picture taken, if one was
   (TRUE: it took a while). */
int bmamiga_do_captures(void);
/* While a menu waits: the web UI is told that there is no picture. */
void bmamiga_refuse_captures(void);

/* For the web UI. Only the caller whose request was accepted (not 0) may
   collect its result; with TIMEOUT it gives up. */
enum bmamiga_capture_result {
	BMAMIGA_CAPTURE_PENDING, BMAMIGA_CAPTURE_SAVED,
	BMAMIGA_CAPTURE_FAILED, BMAMIGA_CAPTURE_TIMED_OUT
};
int bmamiga_request_screen_capture(void);
enum bmamiga_capture_result
bmamiga_screen_capture_result(char name[BMAMIGA_CAPTURE_FILENAME_MAX], int timeout);

#ifdef __cplusplus
}
#endif

#endif /* BMAMIGA_SCREEN_CAPTURE_H_ */
