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
 * low bits of the address), the first one at power on. Or it is one of
 * Opcode's Super Game Cartridges, which supercart.c has.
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
 * The hard drives (adamcore_set_hard_drive()) are image files too, of 512 byte
 * sectors one after another.
 *
 * The printer is served the same way (adamcore_set_printer()), by printer.c,
 * unless FujiNet is on: then it is FujiNet's.
 *
 * The clock is Eve Electronics' card (adamcore_set_clock()), with the
 * network's time.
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
#include "core_state.h"
#include "f18a.h"
#include "h19.h"
#include "supercart.h"
#include "zlib.h"      /* crc32() */
#include "machine.h"   /* adamcore's: its VDP and clocks, for the menu and tests */

#include "../host.h"
#include "adam_machine.h"
#include "bmadam.h"

/* On the Pi the kernel is linked with --wrap=fopen (fswrap.c: the USB
   sticks' folders); the PC simulator has no --wrap, so its calls are sent
   there here. */
#if defined(BMADAM_HOST_LIBC) && !defined(BMADAM_DESKTOP)
FILE *__wrap_fopen(const char *path, const char *mode);
#define fopen __wrap_fopen
#endif

static adamcore *core;
static struct adam_settings settings;
static unsigned frames;
static unsigned starts;
static int restored;           /* from a snapshot: FujiNet mustn't start it again */

/* ---- The cartridge ----------------------------------------------------------- */

#define CART_MAX (1024 * 1024)

static uint8_t *cart;          /* a big one is whole 16K banks */
static uint32_t cart_size;
static unsigned cart_banks;     /* 16K banks */
static unsigned cart_bank;      /* at C000-FFFF */
static int cart_super;          /* not a MegaCart but Opcode's */
static uint32_t cart_sum;       /* as it came: a Super Game Cartridge is written to */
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

static uint8_t super_read(void *ud, uint16_t off, int commit)
{
	(void) ud;
	(void) commit;
	return supercart_read(off);
}

static void super_write(void *ud, uint16_t off, uint8_t v)
{
	(void) ud;
	supercart_write(off, v);
}

static void super_reset(void *ud)
{
	(void) ud;
	supercart_reset();
}

static const adamcore_cart_ops super_ops = {super_read, super_write, super_reset};

static void cart_install(void)
{
	if (core == NULL)
		return;
	if (cart_size > 0x8000) {
		adamcore_cart_insert(core, NULL, 0);
		adamcore_set_cart_ops(core, cart_super ? &super_ops : &mega_ops, NULL);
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
		supercart_save(TRUE);
		supercart_insert(NULL, 0);
		free(cart);
		cart = NULL;
		cart_size = 0;
		cart_sum = 0;
		cart_super = FALSE;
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
	/* A big one is whole 16K banks; a plain cartridge as it is. */
	data = calloc(1, size > 0x8000 ? (size_t) (size + 0x3fff) / 0x4000 * 0x4000 : (size_t) size);
	if (data == NULL || fread(data, 1, (size_t) size, f) != (size_t) size) {
		fclose(f);
		free(data);
		return -1;
	}
	fclose(f);
	supercart_save(TRUE);
	free(cart);
	cart = data;
	cart_size = (uint32_t) size;
	cart_banks = size > 0x8000 ? (unsigned) ((size + 0x3fff) / 0x4000) : 0;
	cart_bank = 0;
	cart_sum = (uint32_t) crc32(0, cart, cart_size);
	cart_super = cart_banks > 0 && supercart_is(cart, cart_banks * 0x4000);
	supercart_insert(cart_super ? cart : NULL, cart_super ? cart_banks * 0x4000 : 0);
	snprintf(cart_path, sizeof cart_path, "%s", path);
	printf("BMAdam: cartridge %s (%ldK%s)\n", path, size / 1024,
	       cart_super ? ", Super Game Cartridge" : size > 0x8000 ? ", MegaCart" : "");
	if (cart_super)
		supercart_load(path, cart_sum);
	cart_install();
	return 0;
}

int adam_cartridge_save(int now)
{
	return supercart_save(now);
}

const char *adam_cartridge_path(void)
{
	return cart_path;
}

/* ---- The expansion ROM --------------------------------------------------------- */

static uint8_t expansion[0x8000];
static uint32_t expansion_size;     /* 0: none */
static char expansion_path[600];

static void expansion_install(void)
{
	if (core != NULL && !settings.colecovision)
		adamcore_set_expansion_rom(core, expansion, expansion_size);
}

int adam_expansion_rom_insert(const char *path)
{
	static uint8_t data[sizeof expansion + 1];
	size_t size;
	FILE *f;
	if (path == NULL) {
		expansion_size = 0;
		expansion_path[0] = '\0';
		expansion_install();
		return 0;
	}
	f = fopen(path, "rb");
	if (f == NULL)
		return -1;
	size = fread(data, 1, sizeof data, f);
	fclose(f);
	if (size < 3 || size > sizeof expansion || data[0] != 0x66 || data[1] != 0x99) {
		printf("BMAdam: %s isn't an expansion ROM\n", path);
		return -1;
	}
	memcpy(expansion, data, size);
	expansion_size = (uint32_t) size;
	snprintf(expansion_path, sizeof expansion_path, "%s", path);
	printf("BMAdam: expansion ROM %s (%uK)\n", path, (unsigned) (size + 1023) / 1024);
	expansion_install();
	return 0;
}

const char *adam_expansion_rom_path(void)
{
	return expansion_path;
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

/* ---- The hard drives ---------------------------------------------------------- */

static struct hard_drive {
	FILE *file;
	int writable;
	uint32_t sectors;
	char path[600];
} hard_drives[ADAM_HARD_DRIVES];

static int hard_read(void *ud, uint32_t sector, uint8_t *buf)
{
	struct hard_drive *h = ud;
	last_access = host_time();
	return fseek(h->file, (long) sector * 512, SEEK_SET) == 0
	       && fread(buf, 1, 512, h->file) == 512;
}

static int hard_write(void *ud, uint32_t sector, const uint8_t *buf)
{
	struct hard_drive *h = ud;
	last_access = host_time();
	return h->writable && fseek(h->file, (long) sector * 512, SEEK_SET) == 0
	       && fwrite(buf, 1, 512, h->file) == 512;
}

static void hard_drive_connect(int n)
{
	static const adamcore_hard_drive_ops ops = {hard_read, hard_write};
	struct hard_drive *h = &hard_drives[n];
	if (core != NULL)
		adamcore_set_hard_drive(core, n, h->file != NULL ? &ops : NULL, h->sectors, h);
}

int adam_hard_drive_insert(int n, const char *path)
{
	struct hard_drive *h;
	FILE *f = NULL;
	long size = 0;
	int writable = TRUE;
	if (n < 0 || n >= ADAM_HARD_DRIVES)
		return -1;
	h = &hard_drives[n];
	if (path != NULL) {
		f = fopen(path, "r+b");
		if (f == NULL) {
			f = fopen(path, "rb");
			writable = FALSE;
		}
		if (f == NULL)
			return -1;
		fseek(f, 0, SEEK_END);
		size = ftell(f);
		/* Less than a cylinder of the smallest is no hard drive. */
		if (size < 1024 * 1024) {
			fclose(f);
			return -1;
		}
	}
	if (h->file != NULL)
		fclose(h->file);
	h->file = f;
	h->writable = writable;
	h->sectors = (uint32_t) (size / 512);
	snprintf(h->path, sizeof h->path, "%s", path != NULL ? path : "");
	if (path != NULL)
		printf("BMAdam: hard drive %d: %s (%u MB%s)\n", n + 1, path,
		       (unsigned) (h->sectors / 2048), writable ? "" : ", read only");
	hard_drive_connect(n);
	return 0;
}

const char *adam_hard_drive_path(int n)
{
	return n >= 0 && n < ADAM_HARD_DRIVES ? hard_drives[n].path : "";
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
	for (i = 0; i < ADAM_HARD_DRIVES; i++)
		if (hard_drives[i].file != NULL && hard_drives[i].writable)
			fflush(hard_drives[i].file);
}

/* ---- The clock card ------------------------------------------------------------ */

/* Eve's clock goes by the network's time. Without a network it starts at the
   start of 2026 when the Pi does, until a program sets it. What a program sets is
   kept until the Pi is switched off, or the network first gives the time. */
#define CLOCK_START 1767225600   /* 2026-01-01 00:00 */

static int64_t clock_set_by;   /* seconds a program has moved it */
static int clock_known;        /* the network has given the time */

static int64_t clock_base(void)
{
	unsigned seconds;
	if (!host_clock_local(&seconds))
		return CLOCK_START + (int64_t) host_time();
	if (!clock_known) {
		clock_known = 1;
		clock_set_by = 0;
	}
	return seconds;
}

static int64_t clock_get(void *ud)
{
	int64_t base = clock_base();
	(void) ud;
	return base + clock_set_by;
}

static void clock_set(void *ud, int64_t seconds)
{
	int64_t base = clock_base();
	(void) ud;
	clock_set_by = seconds - base;
}

static const adamcore_clock_ops clock_ops = {clock_get, clock_set};

/* ---- The machine ------------------------------------------------------------- */

int adam_start(const struct adam_settings *s)
{
	adamcore_config cfg;
	int i;
	if (core != NULL) {
		adam_set_modem(NULL);   /* hangs up */
		adamcore_destroy(core);
		core = NULL;
	}
	settings = *s;
	starts++;
	memset(&cfg, 0, sizeof cfg);
	cfg.os7_rom_data = s->os7;
	cfg.eos_rom_data = s->eos;
	cfg.wp_rom_data = s->writer;
	cfg.start_machine = s->colecovision ? ADAMCORE_MACHINE_CV : ADAMCORE_MACHINE_ADAM;
	cfg.palette = s->palette;
	cfg.sgm = s->sgm;
	cfg.memory_expander = s->memory_expander;
	cfg.audio_rate = s->sound_rate ? (int) s->sound_rate : 48000;
	cfg.boip_listen_port = s->fujinet_port;
	cfg.boip_listen_addr = "0.0.0.0";
	core = adamcore_create(&cfg);
	if (core == NULL)
		return -1;
	if (s->f18a) {
		f18a_set_palette(s->palette);
		if (f18a_connect(core) != 0)
			settings.f18a = 0;
	}
	adamcore_set_block_ops(core, &block_ops, NULL);
	adam_set_printer(s->printer);
	adam_set_printer_card(s->printer_card);
	adam_set_clock(s->clock);
	adam_set_synthesizer(s->synthesizer);
	adam_set_speech_volume(s->speech_volume);
	adam_set_columns80(s->columns80);
	adam_set_modem(s->modem);
	for (i = 0; i < ADAM_HARD_DRIVES; i++)
		hard_drive_connect(i);
	cart_install();
	expansion_install();
	frames = 0;
	restored = FALSE;
	return 0;
}

void adam_set_printer(void (*printer)(void *ud, const uint8_t *data, int n))
{
	settings.printer = printer;
	if (core != NULL && settings.fujinet_port == 0)
		adamcore_set_printer(core, printer, NULL);
}

void adam_set_printer_card(void (*printer)(void *ud, const uint8_t *data, int n))
{
	settings.printer_card = printer;
	if (core != NULL)
		adamcore_set_parallel_printer(core, printer, NULL);
}

void adam_set_clock(int on)
{
	settings.clock = on;
	if (core == NULL)
		return;
	adamcore_set_clock(core, on ? &clock_ops : NULL, NULL);
	if (on && settings.speech != NULL && !adam_is_colecovision()
	    && !adamcore_set_speech_rom(core, settings.speech, 0x800))
		printf("BMAdam: the speech ROM isn't an SP0256-AL2's\n");
}

void adam_set_synthesizer(int on)
{
	settings.synthesizer = on;
	if (core != NULL && !adamcore_set_synthesizer(core, on, settings.speech, 0x800))
		printf("BMAdam: the speech ROM isn't an SP0256-AL2's\n");
}

void adam_set_speech_volume(int percent)
{
	settings.speech_volume = percent;
	if (core != NULL)
		adamcore_set_speech_volume(core, percent);
}

void adam_set_modem(const struct adam_line *line)
{
	adamcore_modem_ops ops;
	settings.modem = line;
	if (core == NULL)
		return;
	if (line != NULL)
		ops = (adamcore_modem_ops) {line->dial, line->hang_up, line->carrier, line->send,
		                            line->receive};
	adamcore_set_modem(core, line != NULL ? &ops : NULL, settings.modem_speed, NULL);
}

void adam_set_modem_speed(int bps)
{
	settings.modem_speed = bps;
	if (core != NULL)
		adamcore_set_modem_speed(core, bps);
}

/* ---- The 80-column unit --------------------------------------------------------- */

static int showing80;         /* the display is the unit's */
static int waiting80;         /* it will be, when something is sent to it */
static unsigned bell_left;    /* samples of its bell still to sound */

#define BELL_HZ     1000
#define BELL_LEVEL  2500

static void columns80_send(void *ud, uint8_t c)
{
	int events;
	(void) ud;
	h19_receive(c);
	if (waiting80) {
		waiting80 = FALSE;
		showing80 = TRUE;
	}
	events = h19_events();
	if (events & H19_SHOW_SELF)
		showing80 = TRUE;
	if (events & H19_SHOW_ADAM)
		showing80 = FALSE;
	if (events & H19_BELL)
		bell_left = settings.sound_rate / 6;
}

static int columns80_receive(void *ud)
{
	(void) ud;
	return h19_answer();
}

/* After a reset the display is the ADAM's. */
static void columns80_wait(void)
{
	showing80 = FALSE;
	waiting80 = TRUE;
}

void adam_set_columns80(int unit)
{
	static const adamcore_serial_ops ops = {columns80_send, columns80_receive};
	settings.columns80 = unit;
	bell_left = 0;
	columns80_wait();
	h19_power(unit == COLUMNS80_EVE);
	if (core == NULL)
		return;
	adamcore_set_serial(core, 0x54, unit == COLUMNS80_ORPHANWARE ? &ops : NULL, NULL);
	adamcore_set_serial(core, 0x4c, unit == COLUMNS80_EVE ? &ops : NULL, NULL);
}

int adam_showing_columns80(void)
{
	return showing80;
}

void adam_show_columns80(int on)
{
	showing80 = on && settings.columns80 != COLUMNS80_NONE && !settings.colecovision;
	waiting80 = FALSE;
}

/* The bell, over the ADAM's sound. */
static void add_bell(int16_t *samples, int n)
{
	int i;
	for (i = 0; i < n && bell_left > 0; i++, bell_left--) {
		int v = samples[i] + (bell_left * 2 * BELL_HZ / settings.sound_rate % 2 ? BELL_LEVEL
		                                                                       : -BELL_LEVEL);
		samples[i] = (int16_t) (v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
}

int adam_fujinet_connected(void)
{
	return core != NULL && adamcore_boip_connected(core);
}

const struct adam_settings *adam_settings_now(void)
{
	return &settings;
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
	/* adamcore starts the ADAM again when a FujiNet first connects, for EOS to find
	   it: not the program of a snapshot. */
	if (restored && adamcore_boip_connected(core)) {
		core->pending_reset = -1;
		restored = FALSE;
	}
}

double adam_frame_rate(void)
{
	return (double) ADAM_CPU_CLOCK / (ADAM_LINE_TSTATES * ADAM_FRAME_LINES);
}

unsigned adam_frames(void)
{
	return frames;
}

int adam_has_f18a(void)
{
	return core != NULL && settings.f18a;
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
	f18a_set_palette(palette);
}

void adam_sound(int16_t *samples, int n)
{
	if (core != NULL)
		adamcore_render_audio(core, samples, n);
	else
		memset(samples, 0, (size_t) n * sizeof *samples);
	add_bell(samples, n);
}

void adam_reset(int game, int power)
{
	if (core == NULL)
		return;
	if (power) {
		adam_start(&settings);
		return;
	}
	restored = FALSE;
	starts++;
	/* adamcore leaves the cartridge alone: it isn't told of a reset. A Super Game
	   Cartridge starts only with its first bank where the console looks. */
	supercart_reset();
	adamcore_request_reset(core, game ? 1 : 0);
	columns80_wait();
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
	unsigned hi = 0x7f, lo;
	/* The Super Action Controller's third and fourth buttons are more keys
	   of the keypad: 12 and 13, and 14 is both. */
	if (bits & (HAND_FIRE_3 | HAND_FIRE_4))
		keypad = !(bits & HAND_FIRE_4) ? 12 : !(bits & HAND_FIRE_3) ? 13 : 14;
	lo = 0x70 | (keypad >= 0 && keypad <= 14 ? (unsigned) keypad : 0x0f);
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

/* ---- Cheats -------------------------------------------------------------------- */

unsigned adam_starts(void)
{
	return starts;
}

/* Whether a cartridge has memory at an address: the console's 1K, once, though it is there
   eight times over; or what it has switched on of a Super Game Module's. */
static int cartridge_memory(unsigned a)
{
	if (a < 0x2000)
		return core->cv && core->sgm_bios_off;
	return core->sgm_ram_en ? a < 0x8000 : a >= 0x7000 && a < 0x7400;
}

int adam_memory(unsigned address)
{
	if (core == NULL || address > 0xffff)
		return -1;
	if (!settings.colecovision && !adam_game_mode())
		return core->ram[address];
	return cartridge_memory(address) ? adamcore_peek(core, (uint16_t) address) : -1;
}

void adam_set_memory(unsigned address, uint8_t value)
{
	if (adam_memory(address) < 0)
		return;
	if (!settings.colecovision && !adam_game_mode())
		core->ram[address] = value;
	else
		adamcore_poke(core, (uint16_t) address, value);
}

/* ---- Snapshots --------------------------------------------------------------- */

void adam_state(struct snapshot_io *io)
{
	uint32_t bank = cart_bank;
	core_state(io, core);
	SNAP(io, bank);
	SNAP(io, showing80);
	SNAP(io, waiting80);
	if (settings.columns80 != COLUMNS80_NONE)
		h19_state(io);
	if (settings.f18a)
		f18a_state(io);
	if (io->version >= 2)
		core_modem_state(io, core);
	if (io->version >= 5)
		supercart_state(io);
	if (io->way != SNAPSHOT_LOAD)
		return;
	cart_bank = cart_banks > 0 ? bank % cart_banks : 0;
	bell_left = 0;
	restored = settings.fujinet_port > 0 && !adamcore_boip_connected(core);
}

uint32_t adam_cartridge_sum(void)
{
	return cart_sum;
}

uint32_t adam_expansion_rom_sum(void)
{
	return expansion_size > 0 ? (uint32_t) crc32(0, expansion, expansion_size) : 0;
}

uint32_t adam_media_sum(int drive)
{
	static uint8_t buf[16384];
	uLong sum = 0;
	size_t n;
	FILE *f = drives[drive].file;
	if (f == NULL || fseek(f, 0, SEEK_SET) != 0)
		return 0;
	while ((n = fread(buf, 1, sizeof buf, f)) > 0)
		sum = crc32(sum, buf, (uInt) n);
	return (uint32_t) sum;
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
	if (showing80) {
		h19_text(out, size);
		return;
	}
	if (settings.f18a) {
		f18a_text(out, size);
		return;
	}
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
