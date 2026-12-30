/*
 * osd.c - BMAmiga's on-screen display: menus, file browser, text entry.
 *
 * From BMCoco and BMAmiga. Text is drawn with a public domain 8x8 font
 * (the IBM VGA font, as Amiberry's libretro on-screen keyboard has it,
 * src/osdep/imgui_osk_font.h), each character doubled to 16x20 pixels in
 * a 640x480 area: 40 columns by 24 rows.
 *
 * This file is part of BMAmiga, a bare metal Amiga emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "../host.h"
#include "bmamiga.h"
#include "osd.h"

#include "osdep/imgui_osk_font.h"

#define OSD_W 640
#define OSD_H 480
#define CELL_W 16
#define CELL_H 20

/* RGB565 colours: Workbench 1.3's blue, white and orange. */
#define C_BLACK   0x02b5  /* the background: Workbench 1.3 blue (0x05a) */
#define C_GREEN   0xffff  /* text: white */
#define C_DKGREEN 0x8c71  /* labels and hints: grey */
#define C_ORANGE  0xfc40  /* the selection: Workbench orange (0xf80) */
#define C_RED     0xf800

#define REPEAT_DELAY 0.40
#define REPEAT_RATE  0.06

static int is_open;
static int closing;

static void flush_input(void);

/* ---- Drawing --------------------------------------------------------------- */

static uint16_t *osd_fb(int *pitch)
{
	return bmamiga_framebuffer(pitch);
}

/* A glyph of the 8x8 font (8 bytes, a row each, the leftmost pixel in
   bit 0; the font starts at '!'), each pixel drawn 2x2, with 2 blank lines
   above and below. */
static void draw_char_at(uint16_t *fb, int pitch, int x, int y, unsigned char c,
                         uint16_t fg, uint16_t bg)
{
	const uint8_t *glyph = NULL;
	int row, col;
	if (c >= 0x80 || c < 0x20)
		c = '?';
	if (c >= OSK_FONT_FIRST_CHAR && c - OSK_FONT_FIRST_CHAR < OSK_FONT_GLYPHS)
		glyph = &osk_font_8x8[(c - OSK_FONT_FIRST_CHAR) * 8];
	for (row = 0; row < CELL_H; row++) {
		uint16_t *p = fb + (y + row) * pitch + x;
		int font_row = (row - 2) / 2;
		unsigned bits = glyph != NULL && row >= 2 && font_row < 8 ? glyph[font_row] : 0;
		for (col = 0; col < 8; col++) {
			uint16_t colour = (bits & (1u << col)) ? fg : bg;
			p[0] = colour;
			p[1] = colour;
			p += 2;
		}
	}
}

static void put_text(int col, int row, const char *text, uint16_t fg, uint16_t bg)
{
	int pitch;
	uint16_t *fb = osd_fb(&pitch);
	for (; *text != '\0' && col < OSD_COLS; text++, col++) {
		if (col >= 0)
			draw_char_at(fb, pitch, col * CELL_W, row * CELL_H,
			             (unsigned char) *text, fg, bg);
	}
}

static void fill_row(int row, uint16_t bg)
{
	int pitch, y, x;
	uint16_t *fb = osd_fb(&pitch);
	for (y = row * CELL_H; y < (row + 1) * CELL_H; y++)
		for (x = 0; x < OSD_W; x++)
			fb[y * pitch + x] = bg;
}

static void clear_screen(void)
{
	int row;
	for (row = 0; row < OSD_ROWS; row++)
		fill_row(row, C_BLACK);
}

/* Text of at most WIDTH characters, cut with "..." if longer. */
static void fit(char *dst, size_t size, const char *src, int width)
{
	size_t len = strlen(src);
	if (width < 0)
		width = 0;
	if ((int) len <= width) {
		snprintf(dst, size, "%s", src);
	} else if (width > 3) {
		snprintf(dst, size, "%.*s...", width - 3, src);
	} else {
		snprintf(dst, size, "%.*s", width, src);
	}
}

static void put_centred(int row, const char *text, uint16_t fg, uint16_t bg)
{
	char line[OSD_COLS + 1];
	fit(line, sizeof(line), text, OSD_COLS);
	put_text((OSD_COLS - (int) strlen(line)) / 2, row, line, fg, bg);
}

static void draw_frame(const char *title, const char *hint)
{
	clear_screen();
	fill_row(0, C_GREEN);
	put_centred(0, title, C_BLACK, C_GREEN);
	if (hint != NULL)
		put_centred(OSD_ROWS - 1, hint, C_DKGREEN, C_BLACK);
}

/* ---- The start-up screen ------------------------------------------------------ */

/* A glyph of the font, each pixel drawn SCALE x SCALE, in FG only. */
static void draw_big_char(uint16_t *fb, int pitch, int x, int y, unsigned char c,
                          int scale, uint16_t fg)
{
	const uint8_t *glyph;
	int row, col, i, j;
	if (c < OSK_FONT_FIRST_CHAR || c - OSK_FONT_FIRST_CHAR >= OSK_FONT_GLYPHS)
		return;
	glyph = &osk_font_8x8[(c - OSK_FONT_FIRST_CHAR) * 8];
	for (row = 0; row < 8; row++)
		for (col = 0; col < 8; col++)
			if (glyph[row] & (1u << col))
				for (i = 0; i < scale; i++)
					for (j = 0; j < scale; j++)
						fb[(y + row * scale + i) * pitch + x + col * scale + j] = fg;
}

static void draw_big_text(int y, const char *text, int scale, uint16_t fg)
{
	int pitch, x = (OSD_W - (int) strlen(text) * 8 * scale) / 2;
	uint16_t *fb = osd_fb(&pitch);
	for (; *text != '\0'; text++, x += 8 * scale)
		draw_big_char(fb, pitch, x, y, (unsigned char) *text, scale, fg);
}

void osd_splash(const char *version, const char *status)
{
	/* The Amiga logo's rainbow, under the name. */
	static const uint16_t rainbow[] = {0xf800, 0xfc40, 0xffe0, 0x07e0, 0x041f, 0x801f};
	int pitch, i, x, y;
	uint16_t *fb = osd_fb(&pitch);
	char line[OSD_COLS + 1];
	clear_screen();
	draw_big_text(150, "BMAmiga", 7, C_GREEN);
	for (i = 0; i < 6; i++)
		for (y = 214 + i * 4; y < 218 + i * 4; y++)
			for (x = 124; x < 516; x++)
				fb[y * pitch + x] = rainbow[i];
	fit(line, sizeof line, version, OSD_COLS);
	draw_big_text(262, line, 2, C_GREEN);
	fit(line, sizeof line, status, OSD_COLS);
	draw_big_text(330, line, 2, C_ORANGE);
	bmamiga_osd_view(TRUE);
}

void osd_splash_note(const char *note)
{
	char line[2 * OSD_COLS + 1];
	fit(line, sizeof line, note, 2 * OSD_COLS);
	draw_big_text(380, line, 1, C_GREEN);
}

/* ---- Opening and closing ------------------------------------------------------ */

void osd_open(void)
{
	if (is_open)
		return;
	is_open = TRUE;
	closing = FALSE;
	flush_input();
	clear_screen();
	bmamiga_osd_view(TRUE);
}

void osd_close(void)
{
	if (!is_open)
		return;
	is_open = FALSE;
	closing = FALSE;
	flush_input();
	clear_screen();
	bmamiga_osd_view(FALSE);
}

int osd_is_open(void)
{
	return is_open;
}

int osd_closing(void)
{
	return closing;
}

/* ---- Input --------------------------------------------------------------------- */

/* The character a key types (US layout). */
static int key_char(int usage)
{
	static const char normal[] = "1234567890\n\033\b\t -=[]\\#;'`,./";
	static const char shifted[] = "!@#$%^&*()\n\033\b\t _+{}|~:\"~<>?";
	unsigned mods = host_key_modifiers();
	int shift = (mods & 0x22) != 0;
	if (mods & 0x11)  /* Ctrl */
		return 0;
	if (usage >= 0x04 && usage <= 0x1d)
		return (shift ? 'A' : 'a') + usage - 0x04;
	if (usage >= 0x1e && usage <= 0x38) {
		int c = (shift ? shifted : normal)[usage - 0x1e];
		return c >= ' ' ? c : 0;
	}
	return 0;
}

static int map_usage(int usage)
{
	switch (usage) {
	case USAGE_UP: return OSD_KEY_UP;
	case USAGE_DOWN: return OSD_KEY_DOWN;
	case USAGE_LEFT: return OSD_KEY_LEFT;
	case USAGE_RIGHT: return OSD_KEY_RIGHT;
	case USAGE_PAGEUP: return OSD_KEY_PGUP;
	case USAGE_PAGEDOWN: return OSD_KEY_PGDN;
	case USAGE_HOME: return OSD_KEY_HOME;
	case USAGE_END: return OSD_KEY_END;
	case USAGE_RETURN:
	case USAGE_KP_ENTER: return OSD_KEY_ENTER;
	case USAGE_ESCAPE: return OSD_KEY_BACK;
	case USAGE_BACKSPACE: return OSD_KEY_BACKSPACE;
	case USAGE_DELETE: return OSD_KEY_DELETE;
	case KEY_MENU: return OSD_KEY_MENU;
	default: return key_char(usage);
	}
}

static int pad_last[HOST_PADS];
static int repeat_usage = -1;
static int repeat_pad_key = OSD_KEY_NONE;
static double repeat_next;

/* Gamepad buttons that were pressed since last time, as OSD keys. */
static int read_pads(double now)
{
	int pad;
	for (pad = 0; pad < HOST_PADS; pad++) {
		int state = host_pad_state(pad);
		int pressed;
		if (state < 0)
			state = 0;
		pressed = state & ~pad_last[pad];
		pad_last[pad] = state;
		if ((pressed & HOST_PAD_HOME)
		    || ((pressed & (HOST_PAD_SELECT | HOST_PAD_START))
		        && (state & HOST_PAD_SELECT) && (state & HOST_PAD_START)))
			return OSD_KEY_MENU;
		if (pressed & HOST_PAD_A)
			return OSD_KEY_ENTER;
		if (pressed & HOST_PAD_B)
			return OSD_KEY_BACK;
		if (pressed & HOST_PAD_L)
			return OSD_KEY_PGUP;
		if (pressed & HOST_PAD_R)
			return OSD_KEY_PGDN;
		if (pressed & (HOST_PAD_UP | HOST_PAD_DOWN | HOST_PAD_LEFT | HOST_PAD_RIGHT)) {
			repeat_pad_key = (pressed & HOST_PAD_UP) ? OSD_KEY_UP
			                 : (pressed & HOST_PAD_DOWN) ? OSD_KEY_DOWN
			                 : (pressed & HOST_PAD_LEFT) ? OSD_KEY_LEFT
			                 : OSD_KEY_RIGHT;
			repeat_usage = -1;
			repeat_next = now + REPEAT_DELAY;
			return repeat_pad_key;
		}
	}
	return OSD_KEY_NONE;
}

static int pad_direction_held(int key)
{
	int pad, bit;
	switch (key) {
	case OSD_KEY_UP: bit = HOST_PAD_UP; break;
	case OSD_KEY_DOWN: bit = HOST_PAD_DOWN; break;
	case OSD_KEY_LEFT: bit = HOST_PAD_LEFT; break;
	case OSD_KEY_RIGHT: bit = HOST_PAD_RIGHT; break;
	default: return FALSE;
	}
	for (pad = 0; pad < HOST_PADS; pad++) {
		int state = host_pad_state(pad);
		if (state > 0 && (state & bit))
			return TRUE;
	}
	return FALSE;
}

/* Forgets gamepad presses, so they don't act when pads count again. */
static void flush_pads(void)
{
	int pad;
	for (pad = 0; pad < HOST_PADS; pad++) {
		int state = host_pad_state(pad);
		pad_last[pad] = state < 0 ? 0 : state;
	}
}

/* Empties the input queues, so keys pressed before don't act in the menu
   (or in the emulator, after it). */
static void flush_input(void)
{
	int usage, pressed, pad;
	while (host_key_event(&usage, &pressed))
		;
	for (pad = 0; pad < HOST_PADS; pad++) {
		int state = host_pad_state(pad);
		pad_last[pad] = state < 0 ? 0 : state;
	}
	repeat_usage = -1;
	repeat_pad_key = OSD_KEY_NONE;
}

/* One look at the keyboard and gamepads. */
static int poll_input(int pads)
{
	int usage, pressed, key;
	double now = host_time();

	if (bmamiga_pending_requests()) {
		closing = TRUE;
		return OSD_KEY_MENU;
	}
	while (host_key_event(&usage, &pressed)) {
		if (!pressed) {
			if (usage == repeat_usage)
				repeat_usage = -1;
			continue;
		}
		if (usage == USAGE_POWER) {
			/* Shut Down, as during play (platform.c). */
			bmamiga_request_power(1);
			closing = TRUE;
			return OSD_KEY_MENU;
		}
		key = map_usage(usage);
		if (key == OSD_KEY_NONE)
			continue;
		repeat_usage = usage;
		repeat_pad_key = OSD_KEY_NONE;
		repeat_next = now + REPEAT_DELAY;
		if (key == OSD_KEY_MENU)
			closing = TRUE;
		return key;
	}
	if (pads) {
		key = read_pads(now);
		if (key != OSD_KEY_NONE) {
			if (key == OSD_KEY_MENU)
				closing = TRUE;
			return key;
		}
	}
	if (now >= repeat_next) {
		if (repeat_usage >= 0 && host_key_down(repeat_usage)) {
			key = map_usage(repeat_usage);
			repeat_next = now + REPEAT_RATE;
			/* Only movement and deleting repeat. */
			if (key >= OSD_KEY_UP && key != OSD_KEY_ENTER && key != OSD_KEY_BACK
			    && key != OSD_KEY_MENU)
				return key;
		} else if (pads && repeat_pad_key != OSD_KEY_NONE
		           && pad_direction_held(repeat_pad_key)) {
			repeat_next = now + REPEAT_RATE;
			return repeat_pad_key;
		}
	}
	return OSD_KEY_NONE;
}

int osd_poll_key(int pads)
{
	int key;
	if (closing)
		return OSD_KEY_MENU;
	key = poll_input(pads);
	if (key == OSD_KEY_NONE) {
		/* Waits for the next display refresh. */
		bmamiga_idle();
		host_video_present(TRUE);
		if (!pads)
			flush_pads();
	}
	return key;
}

int osd_read_key(void)
{
	for (;;) {
		int key = osd_poll_key(TRUE);
		if (key != OSD_KEY_NONE)
			return key;
	}
}

/* ---- Menus ----------------------------------------------------------------------- */

#define LIST_TOP 2
#define LIST_ROWS (OSD_ROWS - 4)

static int selectable(const struct osd_item *item)
{
	return !(item->flags & OSD_ITEM_LABEL);
}

static void draw_item(int row, const struct osd_item *item, int highlight)
{
	char line[OSD_COLS + 1], text[OSD_COLS + 1], value[OSD_COLS + 1];
	int text_width, value_len = 0, col = 1;
	uint16_t fg = item->flags & OSD_ITEM_LABEL ? C_DKGREEN : C_GREEN;
	uint16_t bg = C_BLACK;

	if (highlight) {
		fg = C_BLACK;
		bg = C_ORANGE;
	}
	memset(line, ' ', OSD_COLS);
	line[OSD_COLS] = '\0';

	if (item->flags & OSD_ITEM_CHECK) {
		memcpy(line + col, item->flags & OSD_ITEM_CHECKED ? "[X] " : "[ ] ", 4);
		col += 4;
	}
	if (item->value != NULL) {
		fit(value, sizeof(value), item->value, OSD_COLS / 2);
		value_len = (int) strlen(value);
	}
	if (item->flags & OSD_ITEM_SUBMENU)
		value_len = value_len > 0 ? value_len + 2 : 1;
	text_width = OSD_COLS - 1 - col - (value_len > 0 ? value_len + 1 : 0);
	fit(text, sizeof(text), item->text, text_width);
	memcpy(line + col, text, strlen(text));
	if (item->value != NULL)
		memcpy(line + OSD_COLS - 1 - value_len, value, strlen(value));
	if (item->flags & OSD_ITEM_SUBMENU)
		line[OSD_COLS - 2] = '>';

	put_text(0, row, line, fg, bg);
}

int osd_menu(const char *title, const struct osd_item *items, int n, int *selected)
{
	int sel = selected != NULL ? *selected : 0;
	int top = 0;

	if (n <= 0)
		return -1;
	if (sel < 0 || sel >= n)
		sel = 0;
	/* Start on something that can be chosen. */
	if (!selectable(&items[sel])) {
		int i;
		for (i = 0; i < n && !selectable(&items[(sel + i) % n]); i++)
			;
		sel = (sel + i) % n;
	}

	for (;;) {
		int i, key, step = 0;

		if (sel < top)
			top = sel;
		if (sel >= top + LIST_ROWS)
			top = sel - LIST_ROWS + 1;

		draw_frame(title, "Enter: choose   Esc: back   F12: close");
		for (i = 0; i < LIST_ROWS && top + i < n; i++)
			draw_item(LIST_TOP + i, &items[top + i], top + i == sel);
		if (top > 0)
			put_text(OSD_COLS - 1, LIST_TOP - 1, "^", C_DKGREEN, C_BLACK);
		if (top + LIST_ROWS < n)
			put_text(OSD_COLS - 1, LIST_TOP + LIST_ROWS, "v", C_DKGREEN, C_BLACK);

		key = osd_read_key();
		switch (key) {
		case OSD_KEY_UP: step = -1; break;
		case OSD_KEY_DOWN: step = 1; break;
		case OSD_KEY_PGUP: step = -LIST_ROWS; break;
		case OSD_KEY_PGDN: step = LIST_ROWS; break;
		case OSD_KEY_HOME: sel = -1; step = 1; break;
		case OSD_KEY_END: sel = n; step = -1; break;
		case ' ':
		case OSD_KEY_ENTER:
		case OSD_KEY_RIGHT:
			if (key == OSD_KEY_RIGHT && !(items[sel].flags & OSD_ITEM_SUBMENU))
				break;
			/* Space ticks a [ ] item, as in a PC's setup screens. */
			if (key == ' ' && !(items[sel].flags & OSD_ITEM_CHECK))
				break;
			if (selected != NULL)
				*selected = sel;
			return items[sel].id;
		case OSD_KEY_BACK:
		case OSD_KEY_LEFT:
		case OSD_KEY_BACKSPACE:
		case OSD_KEY_MENU:
			if (selected != NULL)
				*selected = sel;
			return -1;
		default:
			/* A letter jumps to the next item starting with it. */
			if (key > ' ' && key < 0x7f) {
				for (i = 1; i <= n; i++) {
					int j = (sel + i) % n;
					if (selectable(&items[j])
					    && tolower((unsigned char) items[j].text[0]) == tolower(key)) {
						sel = j;
						break;
					}
				}
			}
			break;
		}
		if (step != 0) {
			/* Moves by STEP, then on to the nearest item that can be
			   chosen, staying within the list. */
			int dir = step > 0 ? 1 : -1;
			int target = sel + step;
			if (target < 0)
				target = 0;
			if (target >= n)
				target = n - 1;
			while (target >= 0 && target < n && !selectable(&items[target]))
				target += dir;
			if (target < 0 || target >= n) {
				target = sel + step;
				dir = -dir;
				if (target < 0)
					target = 0;
				if (target >= n)
					target = n - 1;
				while (target >= 0 && target < n && !selectable(&items[target]))
					target += dir;
			}
			if (target >= 0 && target < n)
				sel = target;
		}
	}
}

int osd_choose(const char *title, const char *const choices[], int current)
{
	struct osd_item items[64];
	int n, sel = current;
	for (n = 0; choices[n] != NULL && n < 64; n++) {
		items[n].text = choices[n];
		items[n].value = n == current ? "*" : NULL;
		items[n].flags = 0;
		items[n].id = n;
	}
	return osd_menu(title, items, n, &sel);
}

int osd_edit(const char *title, char *text, size_t size, int secret)
{
	char buf[128];
	size_t len;
	(void) secret;  /* shown while typed, so it can be checked */
	snprintf(buf, sizeof(buf), "%s", text);
	if (size > sizeof(buf))
		size = sizeof(buf);
	len = strlen(buf);

	for (;;) {
		char line[OSD_COLS + 1];
		int key;
		const char *shown = buf;
		/* The end of the text, if it's too long for the line. */
		if (len > OSD_COLS - 4)
			shown = buf + len - (OSD_COLS - 4);
		draw_frame(title, "Enter: OK   Esc: cancel");
		snprintf(line, sizeof(line), "%s_", shown);
		put_text(2, 5, line, C_GREEN, C_BLACK);

		key = osd_read_key();
		if (key == OSD_KEY_ENTER) {
			snprintf(text, size, "%s", buf);
			return 1;
		}
		if (key == OSD_KEY_BACK || key == OSD_KEY_MENU)
			return 0;
		if (key == OSD_KEY_BACKSPACE || key == OSD_KEY_LEFT) {
			if (len > 0)
				buf[--len] = '\0';
		} else if (key == OSD_KEY_DELETE) {
			len = 0;
			buf[0] = '\0';
		} else if (key >= ' ' && key < 0x7f && len + 1 < size) {
			buf[len++] = (char) key;
			buf[len] = '\0';
		}
	}
}

/* Word wraps TEXT into lines of at most WIDTH characters; returns how many
   lines were drawn from ROW on. */
static int draw_wrapped(int row, int max_rows, const char *text, uint16_t fg)
{
	int drawn = 0;
	while (*text != '\0' && drawn < max_rows) {
		char line[OSD_COLS + 1];
		int len = (int) strcspn(text, "\n");
		int width = OSD_COLS - 2;
		if (len > width) {
			int cut = width;
			while (cut > 0 && text[cut] != ' ')
				cut--;
			len = cut > 0 ? cut : width;
		}
		snprintf(line, sizeof(line), "%.*s", len, text);
		put_text(1, row + drawn, line, fg, C_BLACK);
		drawn++;
		text += len;
		if (*text == ' ' || *text == '\n')
			text++;
	}
	return drawn;
}

void osd_message(const char *text, int wait)
{
	int was_open = is_open;
	if (!was_open)
		osd_open();
	draw_frame("BMAmiga", wait ? "Press any key" : NULL);
	draw_wrapped(5, OSD_ROWS - 7, text, C_GREEN);
	if (wait) {
		osd_read_key();
	} else {
		/* Make sure it's on the screen before something slow happens. */
		host_video_present(TRUE);
		host_video_present(TRUE);
	}
	if (!was_open && wait)
		osd_close();
}

void osd_show_text(const char *title, const char *text, const char *hint)
{
	draw_frame(title, hint);
	draw_wrapped(LIST_TOP, LIST_ROWS, text, C_GREEN);
}

void osd_info(const char *title, const char *text)
{
	osd_show_text(title, text, "Press any key");
	osd_read_key();
}

int osd_confirm(const char *title, const char *question)
{
	struct osd_item items[4] = {
		{question, NULL, OSD_ITEM_LABEL, -1},
		{"", NULL, OSD_ITEM_LABEL, -1},
		{"Yes", NULL, 0, 1},
		{"No", NULL, 0, 0},
	};
	int sel = 3;
	return osd_menu(title, items, 4, &sel) == 1;
}

/* ---- File browser ------------------------------------------------------------- */

struct entry {
	char *name;
	int is_dir;
};

static int compare_entries(const void *a, const void *b)
{
	const struct entry *ea = a, *eb = b;
	if (ea->is_dir != eb->is_dir)
		return eb->is_dir - ea->is_dir;
	return strcasecmp(ea->name, eb->name);
}

static int has_ext(const char *name, const char *const exts[])
{
	const char *dot = strrchr(name, '.');
	int i;
	if (exts == NULL)
		return TRUE;
	if (dot == NULL)
		return FALSE;
	for (i = 0; exts[i] != NULL; i++)
		if (strcasecmp(dot + 1, exts[i]) == 0)
			return TRUE;
	return FALSE;
}

static void join_path(char *out, size_t size, const char *dir, const char *name)
{
	size_t len = strlen(dir);
	if (len > 0 && dir[len - 1] == '/')
		snprintf(out, size, "%s%s", dir, name);
	else
		snprintf(out, size, "%s/%s", dir, name);
}

static void parent_dir(char *dir)
{
	char *slash;
	size_t len = strlen(dir);
	while (len > 1 && dir[len - 1] == '/')
		dir[--len] = '\0';
	slash = strrchr(dir, '/');
	if (slash == NULL)
		strcpy(dir, "/");
	else if (slash == dir)
		dir[1] = '\0';
	else
		*slash = '\0';
}

/* Reads DIR into a sorted list; returns how many entries, or -1. */
static int read_dir(const char *dir, const char *const exts[], struct entry **out)
{
	DIR *d = opendir(dir);
	struct dirent *de;
	struct entry *list = NULL;
	int n = 0, cap = 0;
	if (d == NULL)
		return -1;
	while ((de = readdir(d)) != NULL) {
		char path[512];
		struct stat st;
		int is_dir;
		if (de->d_name[0] == '.')
			continue;
		join_path(path, sizeof(path), dir, de->d_name);
		is_dir = stat(path, &st) == 0 && S_ISDIR(st.st_mode);
		if (!is_dir && !has_ext(de->d_name, exts))
			continue;
		if (n == cap) {
			struct entry *bigger;
			cap = cap ? cap * 2 : 64;
			bigger = realloc(list, cap * sizeof(*list));
			if (bigger == NULL)
				break;
			list = bigger;
		}
		list[n].name = strdup(de->d_name);
		list[n].is_dir = is_dir;
		if (list[n].name == NULL)
			break;
		n++;
	}
	closedir(d);
	qsort(list, n, sizeof(*list), compare_entries);
	*out = list;
	return n;
}

static void free_entries(struct entry *list, int n)
{
	int i;
	for (i = 0; i < n; i++)
		free(list[i].name);
	free(list);
}

/* The same folder, but for a '/' at the end. */
static int same_dir(const char *a, const char *b)
{
	size_t la = strlen(a), lb = strlen(b);
	while (la > 1 && a[la - 1] == '/')
		la--;
	while (lb > 1 && b[lb - 1] == '/')
		lb--;
	return la == lb && strncmp(a, b, la) == 0;
}

/* The other volumes, listed at the card's top: the card's second
   partition (host_volume2(), SD2:) and the USB sticks plugged in
   (host_usb_root(), USB: to USB3:). VOLS gets their roots, NAMES what the
   list shows; returns how many. */
#define MAX_VOLS (1 + HOST_USB_STICKS)
static int other_volumes(const char *vols[MAX_VOLS], const char *names[MAX_VOLS])
{
	static const char *const usb_names[HOST_USB_STICKS] = {
		"USB: (USB stick)", "USB2: (USB stick)", "USB3: (USB stick)"};
	int n = 0, i;
	if (host_volume2() != NULL) {
		vols[n] = host_volume2();
		names[n++] = "SD2: (second partition)";
	}
	for (i = 0; i < HOST_USB_STICKS; i++)
		if (host_usb_stick(i) != 0 && host_usb_root(i) != NULL) {
			vols[n] = host_usb_root(i);
			names[n++] = usb_names[i];
		}
	return n;
}

/* Which of VOLS DIR is the top of, or -1. */
static int top_of_volume(const char *dir, const char *const vols[], int nvols)
{
	int i;
	for (i = 0; i < nvols; i++)
		if (same_dir(dir, vols[i]))
			return i;
	return -1;
}

/* osd_browse(), and osd_browse_dir() with PICK_DIR: "Use This Folder" at
   the top chooses the folder shown. At the card's top, the other volumes
   (other_volumes(): SD2:, USB sticks) are there too, and ".." at the top of
   one goes back to the card. */
static int browse(const char *title, char *dir, size_t dir_size,
                  const char *const exts[], char *path, size_t path_size, int pick_dir)
{
	char came_from[256] = "";

	for (;;) {
		struct entry *list = NULL;
		struct osd_item *items;
		char heading[OSD_COLS * 2];
		int n = read_dir(dir, exts, &list);
		int i, sel = 1, chosen;

		if (n < 0) {
			if (strcmp(dir, "/") != 0) {
				/* Gone (the card changed): start again at the top. */
				snprintf(dir, dir_size, "/");
				continue;
			}
			osd_message("Cannot read the SD card.", TRUE);
			return 0;
		}

		/* The directory, ("Use This Folder"), "..", (the other volumes),
		   then the entries. */
		const char *vols[MAX_VOLS], *vol_names[MAX_VOLS];
		int nvols = other_volumes(vols, vol_names);
		int at_top = same_dir(dir, "/") || same_dir(dir, bmamiga_sd_root());
		int shown_vols = at_top ? nvols : 0;
		int first = (pick_dir ? 3 : 2) + shown_vols;
		items = calloc(n + first, sizeof(*items));
		if (items == NULL) {
			free_entries(list, n);
			return 0;
		}
		snprintf(heading, sizeof(heading), "%s", dir);
		items[0].text = heading;
		items[0].flags = OSD_ITEM_LABEL;
		items[0].id = -2;
		if (pick_dir) {
			items[1].text = "Use This Folder";
			items[1].id = -4;
		}
		items[first - 1 - shown_vols].text = "..";
		items[first - 1 - shown_vols].value = "<DIR>";
		items[first - 1 - shown_vols].id = -3;
		for (i = 0; i < shown_vols; i++) {
			items[first - shown_vols + i].text = vol_names[i];
			items[first - shown_vols + i].value = "<DIR>";
			items[first - shown_vols + i].id = -10 - i;
		}
		for (i = 0; i < n; i++) {
			items[i + first].text = list[i].name;
			items[i + first].value = list[i].is_dir ? "<DIR>" : NULL;
			items[i + first].id = i;
			if (came_from[0] != '\0' && strcmp(list[i].name, came_from) == 0)
				sel = i + first;
		}
		if (pick_dir)
			sel = came_from[0] != '\0' ? sel : 1;
		else if (n > 0 && came_from[0] == '\0')
			sel = first;

		chosen = osd_menu(title, items, n + first, &sel);
		free(items);

		if (chosen == -1) {
			free_entries(list, n);
			return 0;
		}
		if (chosen == -4) {
			snprintf(path, path_size, "%s", dir);
			free_entries(list, n);
			return 1;
		}
		if (chosen <= -10 && chosen > -10 - nvols) {
			snprintf(dir, dir_size, "%s", vols[-10 - chosen]);
			came_from[0] = '\0';
			free_entries(list, n);
			continue;
		}
		if (chosen == -3) {
			char *slash;
			size_t len = strlen(dir);
			if (top_of_volume(dir, vols, nvols) >= 0) {
				/* From another volume's top, back to the card's. */
				snprintf(dir, dir_size, "%s", bmamiga_sd_root());
				came_from[0] = '\0';
				free_entries(list, n);
				continue;
			}
			if (strcmp(dir, "/") == 0) {
				free_entries(list, n);
				continue;
			}
			while (len > 1 && dir[len - 1] == '/')
				dir[--len] = '\0';
			slash = strrchr(dir, '/');
			snprintf(came_from, sizeof(came_from), "%s", slash ? slash + 1 : "");
			parent_dir(dir);
			/* "SD2:/hd"'s parent ("SD2:"): SD2:'s top, as host_volume2()
			   names it (the same for "USB:/x"). */
			i = top_of_volume(dir, vols, nvols);
			if (i >= 0)
				snprintf(dir, dir_size, "%s", vols[i]);
			free_entries(list, n);
			continue;
		}
		if (list[chosen].is_dir) {
			char next[512];
			join_path(next, sizeof(next), dir, list[chosen].name);
			snprintf(dir, dir_size, "%s", next);
			came_from[0] = '\0';
			free_entries(list, n);
			continue;
		}
		join_path(path, path_size, dir, list[chosen].name);
		free_entries(list, n);
		return 1;
	}
}

int osd_browse(const char *title, char *dir, size_t dir_size,
               const char *const exts[], char *path, size_t path_size)
{
	return browse(title, dir, dir_size, exts, path, path_size, FALSE);
}

int osd_browse_dir(const char *title, char *dir, size_t dir_size, char *path, size_t path_size)
{
	static const char *const none[] = {NULL};
	return browse(title, dir, dir_size, none, path, path_size, TRUE);
}

/* ---- Notifications ------------------------------------------------------------ */

static char notify_text[OSD_COLS + 1];
static double notify_until;

void osd_notify_for(const char *text, double seconds)
{
	fit(notify_text, sizeof(notify_text), text, OSD_COLS - 2);
	notify_until = host_time() + seconds;
}

void osd_notify(const char *text)
{
	osd_notify_for(text, 3.0);
}

int osd_notifying(void)
{
	return notify_text[0] != '\0';
}

void osd_draw_notification(uint16_t *fb, int pitch_px, int w, int h)
{
	int len, x, y, i;
	if (notify_text[0] == '\0')
		return;
	if (host_time() > notify_until) {
		notify_text[0] = '\0';
		return;
	}
	len = (int) strlen(notify_text) + 2;
	if (len * CELL_W > w)
		len = w / CELL_W;
	x = (w - len * CELL_W) / 2;
	y = h - CELL_H - 4;
	if (x < 0 || y < 0)
		return;
	draw_char_at(fb, pitch_px, x, y, ' ', C_BLACK, C_GREEN);
	for (i = 0; i < len - 2; i++)
		draw_char_at(fb, pitch_px, x + (i + 1) * CELL_W, y,
		             (unsigned char) notify_text[i], C_BLACK, C_GREEN);
	draw_char_at(fb, pitch_px, x + (len - 1) * CELL_W, y, ' ', C_BLACK, C_GREEN);
}
