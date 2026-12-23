/*
 * input_test.c - updater keyboard and joystick input tests.
 *
 * BMA800XL - A bare metal Atari 800XL emulator for Raspberry Pi
 * Copyright (C) 2026 aminch <https://github.com/aminch>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * Modified for BMAmiga: its host functions.
 *
 * Exercises the updater's input through src/update/update_host.h.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "../../../src/host.h"
#include "../../../src/port/bmamiga.h"
#include "../../../src/update/update_host.h"

static double now;
static int event_ready, event_usage, event_pressed;
static int pad, joystick;

double host_time(void) { return now; }
int host_pad_state(int index) { return index == 0 ? pad : -1; }
int host_gpio_joystick(int port) { return port == 0 ? joystick : 0; }
void host_sleep_us(unsigned us) { (void)us; }
void host_video_present(int wait) { (void)wait; }
void host_reboot(void) {}
void host_log(const char *message) { (void)message; }
void bmamiga_updating(int on) { (void)on; }
void bmamiga_idle(void) {}
static int powered_off;
void bmamiga_request_power(int power_off) { powered_off = power_off; }
static uint16_t screen[480][640];
uint16_t *bmamiga_framebuffer(int *pitch_px) {
  *pitch_px = 640;
  return &screen[0][0];
}
int host_key_event(int *usage, int *pressed) {
  if (!event_ready) return 0;
  *usage = event_usage;
  *pressed = event_pressed;
  event_ready = 0;
  return 1;
}

static void keyboard(int usage, int pressed) {
  assert(!event_ready);
  event_usage = usage;
  event_pressed = pressed;
  event_ready = 1;
}

static void expect(int expected_key, int expected_pressed) {
  int key, pressed;
  assert(uh_read_key(&key, &pressed));
  assert(key == expected_key && pressed == expected_pressed);
}

static void expect_none(void) {
  int key, pressed;
  assert(!uh_read_key(&key, &pressed));
}

int main(void) {
  uh_take_screen(1);
  keyboard(USAGE_DOWN, 1);
  expect(UH_KEY_DOWN, 1);
  now = 0.399;
  expect_none();
  now = 0.401;
  expect(UH_KEY_DOWN, 1);
  expect_none();
  now = 0.460;
  expect_none();
  now = 0.462;
  expect(UH_KEY_DOWN, 1);
  now = 0.8;
  expect(UH_KEY_DOWN, 1);
  expect_none();
  keyboard(USAGE_DOWN, 0);
  expect(UH_KEY_DOWN, 0);
  now = 1.0;
  expect_none();

  keyboard(USAGE_UP, 1);
  expect(UH_KEY_UP, 1);
  now = 1.401;
  expect(UH_KEY_UP, 1);
  now = 1.5;
  keyboard(USAGE_UP, 0);
  expect(UH_KEY_UP, 0);
  expect_none();

  pad = HOST_PAD_UP;
  expect(UH_KEY_UP, 1);
  now = 1.901;
  expect(UH_KEY_UP, 1);
  pad = 0;
  expect(UH_KEY_UP, 0);
  now = 2.0;
  expect_none();

  joystick = HOST_JOY_DOWN;
  expect(UH_KEY_DOWN, 1);
  keyboard(USAGE_DOWN, 1);
  expect(UH_KEY_DOWN, 1);
  joystick = 0;
  expect(UH_KEY_DOWN, 0);
  now = 2.401;
  expect(UH_KEY_DOWN, 1);
  keyboard(USAGE_DOWN, 0);
  expect(UH_KEY_DOWN, 0);
  now = 3.0;
  expect_none();

  keyboard(USAGE_RETURN, 1);
  expect(UH_KEY_SELECT, 1);
  keyboard(USAGE_LEFT, 1);
  expect(UH_KEY_LEFT, 1);
  now = 4.0;
  expect_none();
  keyboard(USAGE_RETURN, 0);
  expect(UH_KEY_SELECT, 0);
  keyboard(USAGE_LEFT, 0);
  expect(UH_KEY_LEFT, 0);

  pad = HOST_PAD_DOWN;
  uh_take_screen(1);
  now = 5.0;
  expect_none();
  pad = 0;
  expect(UH_KEY_DOWN, 0);
  pad = HOST_PAD_DOWN;
  expect(UH_KEY_DOWN, 1);
  uh_take_screen(0);
  now = 6.0;
  expect_none();

  keyboard(USAGE_POWER, 1);
  expect_none();
  assert(powered_off);

  // Drawing stays on the screen, and text on the highlight bar is drawn in
  // the background's colour.
  struct uh_colors c;
  int left, top;
  uh_colors(&c);
  assert(uh_begin_frame(&left, &top) && left == 0 && top == 0);
  uh_draw_rect(-1, -1, 322, 194, c.bg, 1);
  assert(screen[0][0] == c.bg && screen[479][639] == c.bg);
  uh_draw_rect(0, 8, 320, 8, c.hilite, 1);
  assert(screen[19][0] == c.bg && screen[20][0] == c.hilite &&
         screen[39][639] == c.hilite && screen[40][0] == c.bg);
  uh_draw_text("Long enough to run off the right hand edge of the screen", 0,
               8, c.fg);
  uh_draw_text("Below the screen", 0, 192, c.fg);
  int bar_text = 0;
  for (int x = 0; x < 640; x++) {
    for (int y = 20; y < 40; y++) {
      assert(screen[y][x] == c.hilite || screen[y][x] == c.bg);
      bar_text += screen[y][x] == c.bg;
    }
  }
  assert(bar_text > 100);
  uh_draw_text("A", 0, 0, c.fg);
  int text = 0;
  for (int x = 0; x < 16; x++) {
    for (int y = 0; y < 20; y++) {
      text += screen[y][x] == c.fg;
    }
  }
  assert(text > 20);

  puts("updater input and drawing tests passed");
  return 0;
}
