/*
 * f18a.c - an F18A in the TMS9928A's place, for BMAdam.
 *
 * The F18A (Matthew Hagerty's) replaces the ADAM's or the ColecoVision's video chip.
 * It does what that does until a program unlocks it, and then has 80 columns, up to 30
 * lines of text (60 at double height), 64 colours of 4096, scrolling, better sprites
 * and a processor of its own. Here it is pico9918-core (Troy Schrapel's, in
 * third_party/), which adamcore hands the chip's ports and each line of the display.
 *
 * The library's frame starts with the border above the picture, 24 lines before
 * adamcore's, whose line 0 is the picture's first. In a double height mode it draws
 * two lines to each of the display's.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <string.h>

#include "adamcore.h"
#include "machine.h"

#include "f18a.h"
#include "gpu/gpu.h"
#include "impl/pico9918_priv.h"     /* the chip's insides, for snapshots */
#include "pico9918.h"
#include "pico9918_frame.h"

#define DISPLAY_LINES 240       /* of the 262, those the library draws */
#define BORDER_ABOVE  24

static adamcore *machine;
static pico9918_t *chip;
static pico9918_frame_display_t display;
static uint32_t interrupt_line;

/* The frame being drawn, and the last whole one. */
static uint16_t frames[2][F18A_W * F18A_H_MAX];
static int drawing, shown_lines = DISPLAY_LINES;
static uint16_t colours[4096];
static int palette = -1;

uint32_t f18a_time_us(void)
{
	return machine != NULL ? (uint32_t) (machine->cpu.cycles * 1000000 / ADAM_CPU_CLOCK) : 0;
}

/* The library's start-up logos and diagnostics, which a real F18A lacks or shows for
   a moment only. */
void pico9918_splash_reset(void) {}
void pico9918_splash_allow_hide(void) {}
void pico9918_splash_render(uint16_t y, uint32_t frame, uint32_t border, uint32_t lines,
                            uint32_t all, PICO9918_PIXEL_T *pixels) {}
bool pico9918_f18a_badge_render(uint16_t y, uint32_t frame, PICO9918_PIXEL_T *pixels)
{
	return false;
}
void pico9918_diag_config_updated(pico9918_t *c) {}
void pico9918_diag_set_temperature(float t) {}
void pico9918_diag_set_frame_rate(float hz) {}
void pico9918_diag_update_render_time(uint32_t render, uint32_t frame) {}
void pico9918_diag_update(pico9918_t *c, uint32_t frame) {}
void pico9918_diag_render(pico9918_t *c, uint16_t y, uint32_t lines, PICO9918_PIXEL_T *pixels) {}

/* ---- The chip on adamcore's bus --------------------------------------------------- */

static uint8_t read_port(void *ud, int port)
{
	return port ? pico9918_read_status(chip) : pico9918_read_data(chip);
}

static void write_port(void *ud, int port, uint8_t v)
{
	if (port)
		pico9918_write_addr(chip, v);
	else
		pico9918_write_data(chip, v);
}

static int interrupt(void *ud)
{
	return pico9918_interrupt_status(chip);
}

static void reset(void *ud)
{
	pico9918_reset(chip);
	pico9918_gpu_init(chip);
	display.displayPixels = F18A_H_MAX;
	display.interlaced = false;
	display.vPixelScale = 2;
	display.vVirtualPixels = DISPLAY_LINES;
	interrupt_line = pico9918_frame_geometry(chip, &display).triggerScanline;
}

/* The library's line Y. */
static void draw(uint32_t y)
{
	_Alignas(4) PICO9918_PIXEL_T pixels[F18A_W];
	pico9918_scanline_params_t line = {F18A_W, display.vVirtualPixels, false, 0};
	uint16_t *out = frames[drawing] + y * F18A_W;
	int x;
	pico9918_frame_scanline(chip, (uint16_t) y, &line, pixels);
	for (x = 0; x < F18A_W; x++)
		out[x] = colours[pixels[x] & 0xfff];
}

/* The display's line LINE begins: the one before it is drawn, as what the program did
   during it left it. */
static void line_begins(void *ud, int line)
{
	uint32_t each = display.vVirtualPixels / DISPLAY_LINES;     /* 1, or 2 */
	uint32_t y = (uint32_t) (line + BORDER_ABOVE) % ADAM_FRAME_LINES, i;
	if (y > DISPLAY_LINES)
		return;
	for (i = 0; i < each && y > 0; i++)
		draw((y - 1) * each + i);
	if (y * each == interrupt_line)
		pico9918_frame_end_of_scanline(chip);
	if (y == DISPLAY_LINES) {
		shown_lines = display.vVirtualPixels;
		drawing ^= 1;
		pico9918_frame_porch(chip);
		interrupt_line = pico9918_frame_end(chip, 25.0f, 60.0f, &display).triggerScanline;
	}
}

int f18a_connect(adamcore *core)
{
	static const adamcore_video_ops ops = {read_port, write_port, line_begins, interrupt, reset};
	if (chip != NULL)
		pico9918_destroy(chip);
	machine = core;
	chip = pico9918_new();
	if (chip == NULL)
		return -1;
	pico9918_set_chip(chip, PICO9918_CHIP_F18A);
	pico9918_gpu_set_clock(chip, PICO9918_GPU_IPS_F18A);
	memset(frames, 0, sizeof frames);
	if (palette < 0)
		f18a_set_palette(0);
	adamcore_set_video_ops(core, &ops, NULL);
	return 0;
}

/* ---- Snapshots -------------------------------------------------------------------- */

/* The library offers only a copy of its struct, which differs between the 32 and 64 bit
   Pis: this has its fields one by one, and what it keeps outside it. Lines are drawn
   from the registers and the memory each time, so what it draws in isn't here. Compare
   it with struct pico9918_s when the library is updated. */
void f18a_state(struct snapshot_io *io)
{
	uint32_t mode = pico9918_cached_mode, above;

	SNAP_BYTES(io, chip->vram.bytes);
	SNAP_BYTES(io, chip->vram.map.wrksp);
	SNAP(io, chip->currentAddress); SNAP(io, chip->gpuAddress); SNAP(io, chip->gpuCommand);
	SNAP(io, chip->gpuStatus);
	SNAP(io, chip->regWriteStage); SNAP(io, chip->regWriteStage0Value);
	SNAP(io, chip->readAheadBuffer);
	SNAP(io, chip->lockedMask); SNAP(io, chip->unlockCount); SNAP(io, chip->isUnlocked);
	SNAP(io, chip->restart); SNAP(io, chip->flash);
	SNAP(io, chip->gpuSlice); SNAP(io, chip->gpuWp);
	SNAP(io, chip->palWriteStage); SNAP(io, chip->palWriteStage0Value);
	SNAP(io, chip->scanlineHasSprites);
	SNAP(io, chip->counterBase); SNAP(io, chip->counterRunning);
	SNAP_BYTES(io, chip->config);
	SNAP(io, chip->configDirty); SNAP(io, chip->configVdpDirty);
	SNAP(io, chip->frameInt); SNAP(io, chip->frameStatus); SNAP(io, chip->frameDoneInt);

	SNAP(io, mode);
	SNAP(io, pico9918_frame_count);
	SNAP(io, pico9918_v_pixels); SNAP(io, pico9918_v_border); SNAP(io, pico9918_valid_writes);
	SNAP(io, pico9918_v_scale); SNAP(io, pico9918_v_virtual);

	SNAP(io, display.vPixelScale); SNAP(io, display.vVirtualPixels);
	SNAP(io, interrupt_line);
	if (io->way == SNAPSHOT_LOAD) {
		pico9918_cached_mode = (pico9918_mode_t) mode;
		chip->palDirty = 1;
		if (display.vVirtualPixels != 2 * DISPLAY_LINES)
			display.vVirtualPixels = DISPLAY_LINES;
	}
	/* The lines above adamcore's first are drawn at the end of its frame. */
	above = BORDER_ABOVE * 2 * F18A_W;
	snapshot_bytes(io, frames[drawing], above * sizeof frames[0][0]);
}

/* ---- The picture ------------------------------------------------------------------ */

const uint16_t *f18a_picture(int *lines)
{
	*lines = shown_lines;
	return frames[!drawing];
}

void f18a_set_palette(int p)
{
	int c;
	if (p == palette)
		return;
	palette = p;
	for (c = 0; c < 4096; c++) {            /* blue, green, red: 4 bits each */
		int r = (c & 15) * 17, g = (c >> 4 & 15) * 17, b = (c >> 8) * 17;
		int light = (30 * r + 59 * g + 11 * b) / 100;
		if (p == 1)
			r = g = b = light;
		if (p == 3) {
			r = b = 0;
			g = light;
		}
		colours[c] = (uint16_t) ((r * 31 + 127) / 255 << 11 | (g * 63 + 127) / 255 << 5
		                         | (b * 31 + 127) / 255);
	}
}

void f18a_text(char *out, unsigned size)
{
	pico9918_mode_t mode = pico9918_display_mode(chip);
	int cols = mode == TMS_MODE_TEXT80 ? 80 : mode == TMS_MODE_TEXT ? 40 : 32;
	int rows = pico9918_reg_value(chip, PICO9918_REG_ENHANCED1) & PICO9918_R49_ROW30 ? 30 : 24;
	unsigned names = (pico9918_reg_value(chip, TMS_REG_NAME_TABLE) & (cols == 80 ? 0x0c : 0x0f)) << 10;
	unsigned at = 0;
	int r, c;
	for (r = 0; r < rows && at + (unsigned) cols + 2 < size; r++) {
		for (c = 0; c < cols; c++) {
			int ch = pico9918_vram_value(chip, (uint16_t) ((names + r * cols + c) & 0x3fff));
			out[at++] = (char) (ch >= 0x20 && ch < 0x7f ? ch : ' ');
		}
		while (at > 0 && out[at - 1] == ' ')
			at--;
		out[at++] = '\n';
	}
	out[at] = '\0';
}
