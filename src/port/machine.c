/*
 * machine.c - the ADAM or ColecoVision, on adamcore, for BMAdam.
 *
 * adamcore (Thomas Cherryhomes's emulator core, third_party/adamcore)
 * emulates the Z80, the TMS9928A, the SN76489, the ADAM's memory and its
 * AdamNet master; this builds it from the settings and the ROMs, runs it a
 * frame at a time and gives it what it leaves to its host:
 *
 * The cartridge. Up to 32K is adamcore's own; a bigger one is a MegaCart
 * (the bank switched board of the big homebrew games): its last 16K bank
 * at 8000-BFFF, and at C000-FFFF the bank a read of FFC0-FFFF chose (the
 * low bits of the address), the first one at power on.
 *
 * FujiNet: with "fujinet" on, adamcore listens for FujiNet-PC (on
 * "fujinet_port", 9997 as FujiNet-PC's own setting has it) through
 * adamcore_net.c, and its devices are FujiNet's, but for the drives
 * BMAdam has something in.
 *
 * The drives. adamcore leaves AdamNet's disk and data pack drives to a
 * FujiNet on the network, or to the host (adamcore_set_block_ops(), which
 * BMAdam contributed to it): here they are served from image files on the
 * card, a 1K block at a time:
 * disk images (.dsk) as ADAM emulators and FujiNet keep them, each block
 * two 512 byte sectors laid out 5:1 (the second sector 2.5K on, or 1.5K
 * back for the third and fourth block of each four), and data packs (.ddp)
 * a block after another. What the ADAM writes goes straight to the file.
 *
 * The printer is served the same way (adamcore_set_printer()), by printer.c,
 * unless FujiNet is on: then it is FujiNet's.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "adamcore.h"
#include "adamcore_debug.h"
#include "machine.h"   /* adamcore's: its VDP and clocks, for the menu and tests */

#include "../host.h"
#include "adam_machine.h"
#include "bmadam.h"

/* On the Pi the kernel is linked with --wrap=fopen (fswrap.c: the USB
   sticks' folders); the PC simulator has no --wrap, so its calls are sent
   there here. */
#ifdef BMADAM_HOST_LIBC
FILE *__wrap_fopen(const char *path, const char *mode);
#define fopen __wrap_fopen
#endif

static adamcore *core;
static struct adam_settings settings;
static unsigned frames;

/* ---- The cartridge ----------------------------------------------------------- */

#define CART_MAX (1024 * 1024)

static uint8_t *cart;          /* a MegaCart's ROM */
static uint32_t cart_size;
static unsigned cart_banks;     /* 16K banks */
static unsigned cart_bank;      /* at C000-FFFF */
static char cart_path[600];

static uint8_t mega_read(void *ud, uint16_t off, int commit)
{
	(void) ud;
	if (off < 0x4000)
		return cart[(cart_banks - 1) * 0x4000 + off];
	if (off >= 0x7fc0 && commit)
		cart_bank = (off & 0x3f) % cart_banks;
	return cart[cart_bank * 0x4000 + (off - 0x4000)];
}

static void mega_write(void *ud, uint16_t off, uint8_t v)
{
	(void) v;
	mega_read(ud, off, 1);   /* the board sees any access */
}

static void mega_reset(void *ud)
{
	(void) ud;
	cart_bank = 0;
}

static const adamcore_cart_ops mega_ops = {mega_read, mega_write, mega_reset};

static void cart_install(void)
{
	if (core == NULL)
		return;
	if (cart_size > 0x8000) {
		adamcore_cart_insert(core, NULL, 0);
		adamcore_set_cart_ops(core, &mega_ops, NULL);
	} else {
		adamcore_set_cart_ops(core, NULL, NULL);
		adamcore_cart_insert(core, cart, cart_size);
	}
}

int adam_cartridge_insert(const char *path)
{
	FILE *f;
	long size;
	uint8_t *data;
	if (path == NULL) {
		free(cart);
		cart = NULL;
		cart_size = 0;
		cart_path[0] = '\0';
		cart_install();
		return 0;
	}
	f = fopen(path, "rb");
	if (f == NULL)
		return -1;
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size <= 0 || size > CART_MAX) {
		fclose(f);
		return -1;
	}
	/* A MegaCart is whole 16K banks; a plain cartridge as it is. */
	data = calloc(1, size > 0x8000 ? (size_t) (size + 0x3fff) / 0x4000 * 0x4000 : (size_t) size);
	if (data == NULL || fread(data, 1, (size_t) size, f) != (size_t) size) {
		fclose(f);
		free(data);
		return -1;
	}
	fclose(f);
	free(cart);
	cart = data;
	cart_size = (uint32_t) size;
	cart_banks = size > 0x8000 ? (unsigned) ((size + 0x3fff) / 0x4000) : 0;
	cart_bank = 0;
	snprintf(cart_path, sizeof cart_path, "%s", path);
	printf("BMAdam: cartridge %s (%ldK%s)\n", path, size / 1024,
	       size > 0x8000 ? ", MegaCart" : "");
	cart_install();
	return 0;
}

const char *adam_cartridge_path(void)
{
	return cart_path;
}

/* ---- The drives ------------------------------------------------------------- */

static struct drive {
	FILE *file;
	int writable;
	uint32_t blocks;
	int interleaved;          /* a disk image: 5:1 */
	char path[600];
} drives[ADAM_DRIVES];

static double last_access;

/* The second data pack drive is node 8's too: adamcore asks for it as 18H. */
static int node_drive(int node)
{
	if (node == ADAMCORE_BLOCK_TAPE2)
		return ADAM_TAPE_DRIVE_2;
	return node >= 4 && node <= 8 ? node - 4 : -1;
}

/* A block's halves in one piece, where they are next to each other: a data
   pack's. One read or write of the card, not two. */
static int whole_block(long lo, long hi)
{
	return hi == lo + 512;
}

/* Where block B's two halves are in the image. */
static void block_offsets(const struct drive *d, uint32_t b, long *lo, long *hi)
{
	*lo = (long) b * 1024;
	if (!d->interleaved)
		*hi = *lo + 512;
	else
		*hi = (b % 4) < 2 ? *lo + 2560 : *lo - 1536;
}

static int drive_status(void *ud, int node)
{
	int n = node_drive(node);
	(void) ud;
	if (n < 0)
		return ADAMCORE_BLOCK_NO_DRIVE;
	if (drives[n].file != NULL)
		return ADAMCORE_BLOCK_OK;
	/* An empty drive is left to a FujiNet, when there is one, for its
	   own disks there. */
	return settings.fujinet_port > 0 ? ADAMCORE_BLOCK_NO_DRIVE : ADAMCORE_BLOCK_NO_MEDIA;
}

static int drive_read(void *ud, int node, uint32_t block, uint8_t *buf)
{
	int n = node_drive(node);
	struct drive *d;
	long lo, hi;
	(void) ud;
	if (n < 0)
		return ADAMCORE_BLOCK_NO_DRIVE;
	d = &drives[n];
	if (d->file == NULL)
		return ADAMCORE_BLOCK_NO_MEDIA;
	if (block >= d->blocks)
		return ADAMCORE_BLOCK_NO_BLOCK;
	block_offsets(d, block, &lo, &hi);
	if (whole_block(lo, hi)) {
		if (fseek(d->file, lo, SEEK_SET) != 0 || fread(buf, 1, 1024, d->file) != 1024)
			return ADAMCORE_BLOCK_BAD_BLOCK;
	} else if (fseek(d->file, lo, SEEK_SET) != 0 || fread(buf, 1, 512, d->file) != 512
	    || fseek(d->file, hi, SEEK_SET) != 0 || fread(buf + 512, 1, 512, d->file) != 512)
		return ADAMCORE_BLOCK_BAD_BLOCK;
	last_access = host_time();
	return ADAMCORE_BLOCK_OK;
}

static int drive_write(void *ud, int node, uint32_t block, const uint8_t *buf)
{
	int n = node_drive(node);
	struct drive *d;
	long lo, hi;
	(void) ud;
	if (n < 0)
		return ADAMCORE_BLOCK_NO_DRIVE;
	d = &drives[n];
	if (d->file == NULL)
		return ADAMCORE_BLOCK_NO_MEDIA;
	if (block >= d->blocks)
		return ADAMCORE_BLOCK_NO_BLOCK;
	if (!d->writable)
		return ADAMCORE_BLOCK_BAD_BLOCK;
	block_offsets(d, block, &lo, &hi);
	if (whole_block(lo, hi)) {
		if (fseek(d->file, lo, SEEK_SET) != 0 || fwrite(buf, 1, 1024, d->file) != 1024)
			return ADAMCORE_BLOCK_BAD_BLOCK;
	} else if (fseek(d->file, lo, SEEK_SET) != 0 || fwrite(buf, 1, 512, d->file) != 512
	    || fseek(d->file, hi, SEEK_SET) != 0 || fwrite(buf + 512, 1, 512, d->file) != 512)
		return ADAMCORE_BLOCK_BAD_BLOCK;
	last_access = host_time();
	return ADAMCORE_BLOCK_OK;
}

static const adamcore_block_ops block_ops = {drive_status, drive_read, drive_write};

static int has_ext(const char *path, const char *ext)
{
	const char *dot = strrchr(path, '.');
	return dot != NULL && strcasecmp(dot, ext) == 0;
}

int adam_media_insert(int drive, const char *path)
{
	struct drive *d;
	FILE *f;
	long size;
	int writable = TRUE;
	if (drive < 0 || drive >= ADAM_DRIVES)
		return -1;
	d = &drives[drive];
	if (path == NULL) {
		if (d->file != NULL)
			fclose(d->file);
		d->file = NULL;
		d->path[0] = '\0';
		return 0;
	}
	f = fopen(path, "r+b");
	if (f == NULL) {
		f = fopen(path, "rb");
		writable = FALSE;
	}
	if (f == NULL)
		return -1;
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	if (size < 1024) {
		fclose(f);
		return -1;
	}
	if (d->file != NULL)
		fclose(d->file);
	d->file = f;
	d->writable = writable;
	d->blocks = (uint32_t) (size / 1024);
	/* Disk images are interleaved, data packs aren't; nor is a "disk" of a
	   data pack's 256K (TOSEC's Evolution and Smart Filer are data packs
	   named .dsk, and load as one in a disk drive too). */
	d->interleaved = drive < ADAM_DISK_DRIVES && !has_ext(path, ".ddp")
	                 && size != 256 * 1024;
	snprintf(d->path, sizeof d->path, "%s", path);
	printf("BMAdam: %s %d: %s (%u blocks%s)\n", drive < ADAM_DISK_DRIVES ? "disk drive" : "data drive",
	       drive < ADAM_DISK_DRIVES ? drive + 1 : drive - ADAM_TAPE_DRIVE + 1, path, (unsigned) d->blocks,
	       writable ? "" : ", read only");
	return 0;
}

const char *adam_media_path(int drive)
{
	return drive >= 0 && drive < ADAM_DRIVES ? drives[drive].path : "";
}

int adam_media_active(void)
{
	return last_access != 0.0 && host_time() - last_access < 0.3;
}

void adam_media_flush(void)
{
	int i;
	for (i = 0; i < ADAM_DRIVES; i++)
		if (drives[i].file != NULL && drives[i].writable)
			fflush(drives[i].file);
}

/* ---- The machine ------------------------------------------------------------- */

int adam_start(const struct adam_settings *s)
{
	adamcore_config cfg;
	if (core != NULL) {
		adamcore_destroy(core);
		core = NULL;
	}
	settings = *s;
	memset(&cfg, 0, sizeof cfg);
	cfg.os7_rom_data = s->os7;
	cfg.eos_rom_data = s->eos;
	cfg.wp_rom_data = s->writer;
	cfg.start_machine = s->colecovision ? ADAMCORE_MACHINE_CV : ADAMCORE_MACHINE_ADAM;
	cfg.palette = s->palette;
	cfg.sgm = s->sgm;
	cfg.audio_rate = s->sound_rate ? (int) s->sound_rate : 48000;
	cfg.boip_listen_port = s->fujinet_port;
	cfg.boip_listen_addr = "0.0.0.0";
	core = adamcore_create(&cfg);
	if (core == NULL)
		return -1;
	adamcore_set_block_ops(core, &block_ops, NULL);
	adam_set_printer(s->printer);
	cart_install();
	frames = 0;
	return 0;
}

void adam_set_printer(void (*printer)(void *ud, const uint8_t *data, int n))
{
	settings.printer = printer;
	if (core != NULL && settings.fujinet_port == 0)
		adamcore_set_printer(core, printer, NULL);
}

int adam_fujinet_connected(void)
{
	return core != NULL && adamcore_boip_connected(core);
}

int adam_running(void)
{
	return core != NULL;
}

int adam_is_colecovision(void)
{
	return settings.colecovision;
}

int adam_game_mode(void)
{
	int game = 0;

	if (core != NULL && !settings.colecovision)
		adamcore_get_machine_state(core, NULL, NULL, &game);
	return game;
}

void adam_run_frame(void)
{
	if (core == NULL)
		return;
	adamcore_run_frame(core);
	frames++;
}

double adam_frame_rate(void)
{
	return (double) ADAM_CPU_CLOCK / (ADAM_LINE_TSTATES * ADAM_FRAME_LINES);
}

unsigned adam_frames(void)
{
	return frames;
}

const uint16_t *adam_picture(void)
{
	static const uint16_t black[ADAM_PICTURE_W * ADAM_PICTURE_H];
	int w, h;
	return core != NULL ? adamcore_framebuffer(core, &w, &h) : black;
}

void adam_set_palette(int palette)
{
	settings.palette = palette;
	if (core != NULL)
		adamcore_set_palette(core, palette);
}

void adam_sound(int16_t *samples, int n)
{
	if (core != NULL)
		adamcore_render_audio(core, samples, n);
	else
		memset(samples, 0, (size_t) n * sizeof *samples);
}

void adam_reset(int game, int power)
{
	if (core == NULL)
		return;
	if (power) {
		adam_start(&settings);
		return;
	}
	adamcore_request_reset(core, game ? 1 : 0);
}

void adam_key(uint8_t code)
{
	if (core != NULL)
		adamcore_inject_key(core, code);
}

unsigned adam_keys_read(void)
{
	return core != NULL ? core->keyq_r : 0;
}

void adam_controller(int n, int bits, int keypad)
{
	/* adamcore's word: the joystick byte above, the keypad's below, each
	   active low (bits 0-3 the directions, bit 6 the fire button). */
	unsigned hi = 0x7f, lo = 0x70 | (keypad >= 0 && keypad <= 11 ? (unsigned) keypad : 0x0f);
	if (bits & HAND_UP)
		hi &= ~0x01u;
	if (bits & HAND_RIGHT)
		hi &= ~0x02u;
	if (bits & HAND_DOWN)
		hi &= ~0x04u;
	if (bits & HAND_LEFT)
		hi &= ~0x08u;
	if (bits & HAND_FIRE_L)
		hi &= ~0x40u;
	if (bits & HAND_FIRE_R)
		lo &= ~0x40u;
	if (core != NULL)
		adamcore_set_joystick(core, n, (uint16_t) (hi << 8 | lo));
}

void adam_spinner(int n, int steps)
{
	if (core != NULL)
		adamcore_turn_spinner(core, n, steps);
}

/* ---- For the tests ----------------------------------------------------------- */

void adam_screen_text(char *out, unsigned size)
{
	const tms9928a *v;
	int text_mode, cols, r, c;
	unsigned at = 0;
	uint16_t names;
	if (size == 0)
		return;
	out[0] = '\0';
	if (core == NULL)
		return;
	v = &core->vdp;
	text_mode = (v->regs[1] & 0x10) != 0;
	cols = text_mode ? 40 : 32;
	names = (uint16_t) ((v->regs[2] & 0x0f) << 10);
	for (r = 0; r < 24 && at + (unsigned) cols + 2 < size; r++) {
		for (c = 0; c < cols; c++) {
			int ch = v->vram[(names + r * cols + c) & 0x3fff];
			out[at++] = (char) (ch >= 0x20 && ch < 0x7f ? ch : ' ');
		}
		while (at > 0 && out[at - 1] == ' ')
			at--;
		out[at++] = '\n';
	}
	out[at] = '\0';
}
