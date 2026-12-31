/*
 * screen.c - the ADAM's picture on the display, for BMAdam.
 *
 * adamcore draws the TMS9928A's picture, 256x192 pixels, with 10 lines of
 * border above and below, in RGB565 from its own colours. On a TV it has
 * a border all round in the backdrop colour: here 14 pixels each side and
 * 24 lines above and below, 284x240 in all, which filled a 4:3 TV much as
 * the ADAM's did (as BMTI994A, whose TMS9918A it shares). It is drawn
 * doubled, 568x480, into the display's frame buffer (so the menu's
 * notifications and the disk light fit on it), once a frame, when it has
 * changed.
 *
 * The colours (palette=) are adamcore's: worked out from the TMS9928A
 * data sheet's, grey, stronger ones, and a green monitor's.
 *
 * An F18A's (f18a.c) comes with its border, 568 pixels wide and 240 or 480 lines.
 *
 * An 80-column unit's picture (h19.c), 640x500, takes the ADAM's place when it
 * is shown: light grey on black, or green with the green monitor's colours.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../host.h"
#include "adam_machine.h"
#include "bmadam.h"
#include "f18a.h"
#include "h19.h"
#include "profiles.h"

#define CORE_BORDER_Y 10
#define BORDER_X 14
#define BORDER_Y 24
#define ACTIVE_H (ADAM_PICTURE_H - 2 * CORE_BORDER_Y)
#define PICTURE_W (ADAM_PICTURE_W + 2 * BORDER_X)
#define PICTURE_H (ACTIVE_H + 2 * BORDER_Y)
_Static_assert(PICTURE_W == BMADAM_PICTURE_W && PICTURE_H == BMADAM_PICTURE_H,
               "the picture's size in bmadam.h");
#define SCALE 2
_Static_assert(SCALE == 2, "two pixels of the same colour to a byte in bmadam_screen_line()");
_Static_assert(F18A_W == PICTURE_W * SCALE && F18A_H_MAX == PICTURE_H * SCALE,
               "the F18A's picture has the same size");
_Static_assert(H19_W <= BMADAM_CAPTURE_W && H19_H <= BMADAM_FB_H, "the 80-column picture's size");

static const char *const palette_names[BMADAM_PALETTES] = {
	"TMS9928A", "Black and White", "Strong Colours", "Green Monitor"
};

static uint16_t *fb;               /* the display's */
static int fb_pitch;
static int palette = -1;

static uint16_t shown[ADAM_PICTURE_W * ADAM_PICTURE_H];
static int have_shown, bottom_dirty;
static uint16_t shown_f18a[F18A_W * F18A_H_MAX];
static int f18a_lines;             /* of shown_f18a, 0 when the TMS9928A's is shown */
static int columns80;              /* the picture is the 80-column unit's */

int bmadam_palette(void)
{
	if (palette < 0) {
		palette = atoi(bmadam_option("palette", "0"));
		if (palette < 0 || palette >= BMADAM_PALETTES)
			palette = 0;
	}
	return palette;
}

void bmadam_set_palette(int p)
{
	char text[4];
	if (p < 0 || p >= BMADAM_PALETTES)
		return;
	palette = p;
	adam_set_palette(p);
	snprintf(text, sizeof text, "%d", p);
	bmadam_save_setting("palette", text);
}

void bmadam_reload_palette(void)
{
	palette = -1;
	bmadam_palette();
}

const char *bmadam_palette_name(int p)
{
	return p >= 0 && p < BMADAM_PALETTES ? palette_names[p] : "";
}

void bmadam_screen_init(uint16_t *pixels, int pitch_px)
{
	fb = pixels;
	fb_pitch = pitch_px;
	bmadam_palette();
}

/* Picture lines Y0 to Y1 (in the picture with its border, 0 to
   PICTURE_H). */
static void copy_lines(int y0, int y1)
{
	const uint16_t *picture = adam_picture();
	uint16_t border = picture[0];      /* adamcore's top border */
	int x, y;
	for (y = y0; y < y1; y++) {
		uint16_t *dst = fb + (size_t) y * SCALE * fb_pitch;
		if (y < BORDER_Y || y >= BORDER_Y + ACTIVE_H) {
			for (x = 0; x < PICTURE_W * SCALE; x++)
				dst[x] = border;
		} else {
			const uint16_t *src = picture + (y - BORDER_Y + CORE_BORDER_Y) * ADAM_PICTURE_W;
			for (x = 0; x < BORDER_X * SCALE; x++) {
				dst[x] = border;
				dst[(BORDER_X + ADAM_PICTURE_W) * SCALE + x] = border;
			}
			for (x = 0; x < ADAM_PICTURE_W; x++) {
				uint16_t c = src[x];
				dst[(BORDER_X + x) * SCALE] = c;
				dst[(BORDER_X + x) * SCALE + 1] = c;
			}
		}
		memcpy(dst + fb_pitch, dst, PICTURE_W * SCALE * sizeof(*dst));
	}
}

/* How many of the picture's lines at the bottom are drawn over (osd.c's
   notification and statusbar.c's disk light). */
#define OVERLAY_LINES (48 / SCALE)

/* The F18A's picture from the display's line Y0 on. */
static void copy_f18a(int y0)
{
	int y;
	for (y = y0; y < F18A_H_MAX; y++)
		memcpy(fb + (size_t) y * fb_pitch, shown_f18a + y * f18a_lines / F18A_H_MAX * F18A_W,
		       F18A_W * sizeof(*fb));
}

static int show_f18a(int force)
{
	int lines, drawn = FALSE;
	const uint16_t *picture = f18a_picture(&lines);
	size_t size = (size_t) lines * F18A_W * sizeof(*picture);
	if (force || lines != f18a_lines || memcmp(picture, shown_f18a, size) != 0) {
		memcpy(shown_f18a, picture, size);
		f18a_lines = lines;
		copy_f18a(0);
		drawn = TRUE;
	} else if (bottom_dirty) {
		copy_f18a(F18A_H_MAX - OVERLAY_LINES * SCALE);
	}
	bottom_dirty = FALSE;
	return drawn;
}

void bmadam_screen_dirty_bottom(void)
{
	bottom_dirty = TRUE;
}

static uint16_t ink80(void)
{
	return palette == BMADAM_PALETTES - 1 ? 0x37ec : 0xdefb;
}

int bmadam_screen_copy(int force)
{
	const uint16_t *picture = adam_picture();
	if (fb == NULL)
		return FALSE;
	if (columns80 != adam_showing_columns80()) {
		columns80 = !columns80;
		bmadam_apply_view();
		force = TRUE;
	}
	if (columns80) {
		/* All of it, over what was drawn on it: it is seldom. */
		force |= bottom_dirty;
		bottom_dirty = FALSE;
		return h19_draw(fb, fb_pitch, ink80(), 0, force, adam_frames());
	}
	if (adam_has_f18a())
		return show_f18a(force);
	if (f18a_lines != 0) {
		f18a_lines = 0;
		force = TRUE;
	}
	if (force || memcmp(picture, shown, sizeof shown) != 0) {
		memcpy(shown, picture, sizeof shown);
		have_shown = TRUE;
		copy_lines(0, PICTURE_H);
		bottom_dirty = FALSE;
		return TRUE;
	}
	if (bottom_dirty) {
		/* What was drawn over the picture last frame. */
		copy_lines(PICTURE_H - OVERLAY_LINES, PICTURE_H);
		bottom_dirty = FALSE;
	}
	return FALSE;
}

/* The colours in the picture last shown, for captures: adamcore gives RGB565
   and not the TMS9928A's colour numbers, but there are never more than 16. The
   F18A has 64 at a time, but programs can change them on the way down the picture:
   those after the 256th are left black. */
static uint16_t used[256];
static int n_used;

int bmadam_screen_colours(void)
{
	return f18a_lines != 0 && !columns80 ? 256 : 16;
}

static uint8_t colour_index(uint16_t c)
{
	int i;
	for (i = 0; i < n_used; i++)
		if (used[i] == c)
			return (uint8_t) i;
	if (n_used == bmadam_screen_colours())
		return 0;
	used[n_used] = c;
	return (uint8_t) n_used++;
}

/* A line of the ADAM's picture. */
static int picture_line(int y, uint8_t line[PICTURE_W])
{
	int x;
	if (!have_shown || y < 0 || y >= PICTURE_H)
		return FALSE;
	if (y == 0)
		n_used = 0;
	memset(line, colour_index(shown[0]), PICTURE_W);
	if (y >= BORDER_Y && y < BORDER_Y + ACTIVE_H) {
		const uint16_t *src = shown + (y - BORDER_Y + CORE_BORDER_Y) * ADAM_PICTURE_W;
		for (x = 0; x < ADAM_PICTURE_W; x++)
			line[BORDER_X + x] = colour_index(src[x]);
	}
	return TRUE;
}

int bmadam_screen_line(int y, uint8_t line[BMADAM_CAPTURE_W])
{
	static uint8_t pixels[PICTURE_W];
	int x;
	if (columns80) {
		h19_line(y, line);
		return TRUE;
	}
	if (f18a_lines != 0) {
		const uint16_t *src = shown_f18a + y * f18a_lines / F18A_H_MAX * F18A_W;
		if (y == 0) {
			n_used = 0;
			colour_index(0);
		}
		for (x = 0; x < F18A_W; x++)
			line[x] = x > 0 && src[x] == src[x - 1] ? line[x - 1] : colour_index(src[x]);
		return TRUE;
	}
	if (y % SCALE == 0 && !picture_line(y / SCALE, pixels))
		return FALSE;
	for (x = 0; x < PICTURE_W; x++)
		line[x] = (uint8_t) ((pixels[x] & 15) * 0x11);
	return TRUE;
}

int bmadam_screen_palette(uint8_t rgb[256][3])
{
	int i, n = bmadam_screen_colours();
	for (i = 0; i < n; i++) {
		uint16_t c = columns80 ? (i == 1 ? ink80() : 0) : i < n_used ? used[i] : 0;
		int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
		rgb[i][0] = (uint8_t) (r << 3 | r >> 2);
		rgb[i][1] = (uint8_t) (g << 2 | g >> 4);
		rgb[i][2] = (uint8_t) (b << 3 | b >> 2);
	}
	return n;
}

void bmadam_screen_view(int *w, int *h, double *aspect)
{
	*w = columns80 ? H19_W : PICTURE_W * SCALE;
	*h = columns80 ? H19_H : PICTURE_H * SCALE;
	*aspect = 4.0 / 3.0;
}
