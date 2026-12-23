//
// update_host.c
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
// Modified for BMAmiga from BMA800XL's src/update/update_host.c, itself from
// BMC64's: the view is drawn on the on-screen display's 640x480 area, in the
// menu's font and colours (src/port/osd.c), and keys, gamepads and GPIO
// joysticks come from src/host.h.
//
// The updater's only connection to the rest of BMAmiga (see update_host.h).
//

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "../port/bmamiga.h"
#include "update_host.h"

#include "osdep/imgui_osk_font.h"

#ifndef BMAMIGA_VERSION
#define BMAMIGA_VERSION "dev"
#endif

// The view's 8x8 pixel characters are drawn 16x20, as the menus' are.
#define VIEW_W 640
#define VIEW_H 480
#define SCALE_X(x) ((x) * 2)
#define SCALE_Y(y) ((y) * 5 / 2)

// The menus' colours (src/port/osd.c), RGB565. The highlight bar is the
// selection's orange, and text drawn on it takes the background's colour.
#define COL_BG 0x02b5
#define COL_FG 0xffff
#define COL_HILITE 0xfc40
#define COL_DIM 0x8c71
#define COL_NOTE 0xffe0

const char *uh_version(void) { return BMAMIGA_VERSION; }

const char *uh_board_kernel(void) {
  // The kernel each board's config.txt section boots (see make_all.sh).
#if RASPPI == 4
  return "kernel8-rpi4.img";
#else
  return "kernel_2712.img";
#endif
}

// ---- input ----

// Gamepad and joystick directions and buttons, as one set of bits.
enum {
  JOY_UP = 0x01,
  JOY_DOWN = 0x02,
  JOY_LEFT = 0x04,
  JOY_RIGHT = 0x08,
  JOY_SELECT = 0x10,
  JOY_BACK = 0x20,
};

static unsigned joy_last;

enum { REPEAT_KEYBOARD = 1, REPEAT_JOYSTICK = 2 };

static struct {
  unsigned held;
  double next;
} repeat[2];

static void repeat_key(int key, int pressed, unsigned source) {
  if (key != UH_KEY_UP && key != UH_KEY_DOWN) {
    return;
  }
  int i = key == UH_KEY_UP ? 0 : 1;
  if (pressed) {
    if (!repeat[i].held) {
      repeat[i].next = host_time() + 0.4;
    }
    repeat[i].held |= source;
  } else {
    repeat[i].held &= ~source;
  }
}

static unsigned joy_state(void) {
  unsigned bits = 0;
  for (int pad = 0; pad < HOST_PADS; pad++) {
    int s = host_pad_state(pad);
    if (s < 0) {
      continue;
    }
    if (s & HOST_PAD_UP) bits |= JOY_UP;
    if (s & HOST_PAD_DOWN) bits |= JOY_DOWN;
    if (s & HOST_PAD_LEFT) bits |= JOY_LEFT;
    if (s & HOST_PAD_RIGHT) bits |= JOY_RIGHT;
    if (s & HOST_PAD_A) bits |= JOY_SELECT;
    if (s & HOST_PAD_B) bits |= JOY_BACK;
  }
  for (int port = 0; port < 2; port++) {
    int s = host_gpio_joystick(port);
    if (s & HOST_JOY_UP) bits |= JOY_UP;
    if (s & HOST_JOY_DOWN) bits |= JOY_DOWN;
    if (s & HOST_JOY_LEFT) bits |= JOY_LEFT;
    if (s & HOST_JOY_RIGHT) bits |= JOY_RIGHT;
    if (s & HOST_JOY_FIRE) bits |= JOY_SELECT;
  }
  return bits;
}

void uh_take_screen(int active) {
  memset(repeat, 0, sizeof(repeat));
  bmamiga_updating(active);
  if (!active) {
    return;
  }
  // Keys pressed while booting, and buttons already held, don't count.
  int usage, pressed;
  while (host_key_event(&usage, &pressed)) {
  }
  joy_last = joy_state();
}

int uh_read_key(int *key, int *pressed) {
  int usage;
  while (host_key_event(&usage, pressed)) {
    switch (usage) {
    case USAGE_UP:
      *key = UH_KEY_UP;
      repeat_key(*key, *pressed, REPEAT_KEYBOARD);
      return 1;
    case USAGE_DOWN:
      *key = UH_KEY_DOWN;
      repeat_key(*key, *pressed, REPEAT_KEYBOARD);
      return 1;
    case USAGE_LEFT:
      *key = UH_KEY_LEFT;
      return 1;
    case USAGE_RIGHT:
      *key = UH_KEY_RIGHT;
      return 1;
    case USAGE_RETURN:
    case USAGE_KP_ENTER:
    case USAGE_SPACE:
      *key = UH_KEY_SELECT;
      return 1;
    case USAGE_ESCAPE:
    case KEY_MENU:
      *key = UH_KEY_BACK;
      return 1;
    case USAGE_PAGEUP:
      *key = UH_KEY_PAGE_UP;
      return 1;
    case USAGE_PAGEDOWN:
      *key = UH_KEY_PAGE_DOWN;
      return 1;
    case USAGE_POWER: // a Pi 500's power key: Shut Down, as during play
      if (*pressed) {
        bmamiga_request_power(1);
      }
      break;
    default:
      break; // Ignore everything else.
    }
  }

  // One change of a gamepad or joystick at a time.
  static const struct {
    unsigned bit;
    int key;
  } joy_keys[] = {
      {JOY_UP, UH_KEY_UP},         {JOY_DOWN, UH_KEY_DOWN},
      {JOY_LEFT, UH_KEY_LEFT},     {JOY_RIGHT, UH_KEY_RIGHT},
      {JOY_SELECT, UH_KEY_SELECT}, {JOY_BACK, UH_KEY_BACK},
  };
  unsigned now = joy_state();
  unsigned changed = now ^ joy_last;
  for (unsigned i = 0; i < sizeof(joy_keys) / sizeof(joy_keys[0]); i++) {
    if (changed & joy_keys[i].bit) {
      joy_last ^= joy_keys[i].bit;
      *key = joy_keys[i].key;
      *pressed = (now & joy_keys[i].bit) != 0;
      repeat_key(*key, *pressed, REPEAT_JOYSTICK);
      return 1;
    }
  }
  double time = host_time();
  for (int i = 0; i < 2; i++) {
    if (repeat[i].held && time >= repeat[i].next) {
      repeat[i].next = time + 0.06;
      *key = i == 0 ? UH_KEY_UP : UH_KEY_DOWN;
      *pressed = 1;
      return 1;
    }
  }
  return 0;
}

// ---- drawing ----

static uint16_t *screen;
static int screen_pitch;

int uh_begin_frame(int *left, int *top) {
  screen = bmamiga_framebuffer(&screen_pitch);
  if (screen == NULL) {
    return 0;
  }
  *left = 0;
  *top = 0;
  return 1;
}

static void fill(int x0, int y0, int x1, int y1, int color) {
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > VIEW_W) x1 = VIEW_W;
  if (y1 > VIEW_H) y1 = VIEW_H;
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      screen[y * screen_pitch + x] = (uint16_t)color;
    }
  }
}

void uh_draw_text(const char *text, int x, int y, int color) {
  for (; *text != '\0'; text++, x += 8) {
    int ch = (unsigned char)*text;
    if (ch == ' ' || x < 0 || SCALE_X(x + 8) > VIEW_W || y < 0 ||
        SCALE_Y(y + 8) > VIEW_H) {
      continue;
    }
    if (ch < OSK_FONT_FIRST_CHAR || ch >= 0x80 ||
        ch - OSK_FONT_FIRST_CHAR >= OSK_FONT_GLYPHS) {
      ch = '?';
    }
    // The leftmost pixel is in bit 0; two blank lines above and below.
    const uint8_t *glyph = &osk_font_8x8[(ch - OSK_FONT_FIRST_CHAR) * 8];
    for (int row = 0; row < 8; row++) {
      for (int col = 0; col < 8; col++) {
        if (glyph[row] & (1u << col)) {
          int px = SCALE_X(x + col), py = SCALE_Y(y) + 2 + row * 2;
          int on_bar = screen[py * screen_pitch + px] == COL_HILITE;
          fill(px, py, px + 2, py + 2, on_bar ? COL_BG : color);
        }
      }
    }
  }
}

void uh_draw_rect(int x, int y, int w, int h, int color, int filled) {
  // Only the view's border isn't filled, and it is outside the area here.
  if (filled) {
    fill(SCALE_X(x), SCALE_Y(y), SCALE_X(x + w), SCALE_Y(y + h), color);
  }
}

void uh_end_frame(void) { host_video_present(1); }

void uh_colors(struct uh_colors *c) {
  c->bg = COL_BG;
  c->fg = COL_FG;
  c->hilite = COL_HILITE;
  c->border = COL_FG;
  c->dim = COL_DIM;
  c->note = COL_NOTE;
}

// ---- system ----

void uh_poll(void) {
  // The web UI's requests (a reboot too), and Circle's tasks between frames.
  bmamiga_idle();
  host_sleep_us(1000);
}

void uh_reboot(void) { host_reboot(); }

void uh_log(const char *fmt, ...) {
  char line[256];
  int n = snprintf(line, sizeof(line), "update: ");
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line + n, sizeof(line) - n, fmt, ap);
  va_end(ap);
  host_log(line);
}
