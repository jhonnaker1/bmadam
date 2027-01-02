/*
 * supercart.c - Opcode's Super Game Cartridge, the board of its later games for the
 * Super Game Module, which MegaCart's isn't.
 *
 * The cartridge is one flash chip, seen through four windows of 8K. Each has a register,
 * written at the end of the cartridge's space, with the number of the 8K bank in it:
 *
 *   8000-9FFF  FFFFH        C000-DFFF  FFFDH
 *   A000-BFFF  FFFCH        E000-FFFF  FFFEH
 *
 * The games keep their scores and options in a part of the same chip. They write to it as
 * to any such chip (SST's 39SF010 and its like): each command is three or six writes, at
 * the chip's addresses 5555H and 2AAAH (only their low 15 bits count) and where it is for.
 *
 *   program a byte   AA 5555, 55 2AAA, A0 5555, the byte
 *   erase 4K to FF   AA 5555, 55 2AAA, 80 5555, AA 5555, 55 2AAA, 30 in the 4K
 *
 * Both are done here by the next read, so a game that waits for the chip sees that it has
 * finished. Erasing the whole chip, which would be the game itself, and reading the chip's
 * name aren't there.
 *
 * All this is as MiSTer's ADAM core has it (rtl/cv_addr_dec.sv, cv_cart_detect.sv and
 * cv_ocm_flash.sv describe it), and is written anew here.
 *
 * What a game saves goes in a file of its own, never in the cartridge's: the 4K sectors
 * that were written to. It is known by the cartridge's check sum, which is in its name, so
 * it stays the cartridge's when that is renamed. The file (numbers least significant byte
 * first):
 *   0  "BMADAMSC"
 *   8  32 bits: the format's version, 1
 *   12 32 bits: the CRC-32 of the cartridge's image
 *   16 32 bits: how many sectors
 *   20 32 bits: the CRC-32 of the rest
 *   24 each sector: 32 bits, its number, and its 4096 bytes
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "zlib.h"

#include "bmadam.h"
#include "snapshot_io.h"
#include "supercart.h"

#if defined(BMADAM_HOST_LIBC) && !defined(BMADAM_DESKTOP)     /* as in machine.c */
FILE *__wrap_fopen(const char *path, const char *mode);
#define fopen __wrap_fopen
#endif

#define BANK 0x2000u
#define SECTOR 0x1000u
#define SECTORS_MAX 256            /* 1 MB */
#define HEADER 24

static uint8_t *chip;
static uint32_t chip_size;
static uint8_t banks[4];           /* as FFFC-FFFF set them */

/* Where the chip is in a command. */
enum { READY, UNLOCKED, COMMAND, PROGRAM, ERASE, ERASE_UNLOCKED, ERASE_SECTOR, STEPS };
static uint8_t step;

/* ---- The board ------------------------------------------------------------------- */

static int header_at(const uint8_t *p)
{
	return (p[0] == 0x55 && p[1] == 0xaa) || (p[0] == 0xaa && p[1] == 0x55);
}

/* The console starts a cartridge with a header at 8000H. There, at power on, this one has
   the start of its image and a MegaCart its last 16K. */
int supercart_is(const uint8_t *image, uint32_t size)
{
	return size > 0x8000 && header_at(image) && !header_at(image + size - 0x4000);
}

void supercart_reset(void)
{
	static const uint8_t at_first[4] = {3, 2, 1, 0};
	memcpy(banks, at_first, sizeof banks);
	step = READY;
}

static uint32_t chip_address(uint16_t offset)
{
	static const uint8_t window_register[4] = {3, 0, 1, 2};
	uint32_t bank = banks[window_register[offset >> 13 & 3]];
	return bank % (chip_size / BANK) * BANK + (offset & (BANK - 1));
}

uint8_t supercart_read(uint16_t offset)
{
	return chip[chip_address(offset)];
}

/* ---- The chip ---------------------------------------------------------------------- */

static uint8_t written[SECTORS_MAX];   /* the sectors a game has written to */
static int unsaved, still_writing;

static void sector_written(uint32_t address)
{
	written[address / SECTOR] = 1;
	unsaved = still_writing = TRUE;
}

void supercart_write(uint16_t offset, uint8_t value)
{
	uint32_t address;
	int at_5555, at_2aaa, was = step;
	if (offset >= 0x7ffc) {
		banks[offset & 3] = value;
		return;
	}
	address = chip_address(offset);
	at_5555 = (address & 0x7fff) == 0x5555;
	at_2aaa = (address & 0x7fff) == 0x2aaa;
	step = READY;
	switch (was) {
	case READY:
	case ERASE:
		if (at_5555 && value == 0xaa)
			step = (uint8_t) (was + 1);
		break;
	case UNLOCKED:
	case ERASE_UNLOCKED:
		if (at_2aaa && value == 0x55)
			step = (uint8_t) (was + 1);
		break;
	case COMMAND:
		if (at_5555 && value == 0xa0)
			step = PROGRAM;
		else if (at_5555 && value == 0x80)
			step = ERASE;
		break;
	case PROGRAM:
		/* It can only make 0s of 1s. */
		chip[address] &= value;
		sector_written(address);
		break;
	case ERASE_SECTOR:
		if (value == 0x30) {
			memset(chip + address / SECTOR * SECTOR, 0xff, SECTOR);
			sector_written(address);
		}
		break;
	}
}

void supercart_state(struct snapshot_io *io)
{
	SNAP_BYTES(io, banks);
	SNAP(io, step);
	if (step >= STEPS)
		step = READY;
}

/* ---- What the games save ------------------------------------------------------------- */

static char save_folder[256];
static char save_path[640];        /* "": nothing is kept */
static uint32_t chip_sum;

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t) v;
	p[1] = (uint8_t) (v >> 8);
	p[2] = (uint8_t) (v >> 16);
	p[3] = (uint8_t) (v >> 24);
}

static uint32_t get32(const uint8_t *p)
{
	return p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

void supercart_insert(uint8_t *image, uint32_t size)
{
	chip = image;
	chip_size = size;
	memset(written, 0, sizeof written);
	unsaved = still_writing = FALSE;
	save_path[0] = '\0';
	supercart_reset();
}

void supercart_folder(const char *folder)
{
	snprintf(save_folder, sizeof save_folder, "%s", folder != NULL ? folder : "");
}

/* FALSE if there is none, or it isn't whole. */
static int read_save(const char *path)
{
	FILE *f = fopen(path, "rb");
	uint32_t n = 0, i, size = 0;
	uint8_t head[HEADER], *data = NULL;
	int ok = FALSE;
	if (f == NULL)
		return FALSE;
	if (fread(head, 1, HEADER, f) == HEADER && memcmp(head, "BMADAMSC", 8) == 0
	    && get32(head + 8) == 1 && get32(head + 12) == chip_sum
	    && (n = get32(head + 16)) <= chip_size / SECTOR) {
		size = n * (4 + SECTOR);
		data = malloc(size + 1);
		ok = data != NULL && fread(data, 1, size, f) == size
		     && (uint32_t) crc32(0, data, size) == get32(head + 20);
	}
	fclose(f);
	for (i = 0; ok && i < n; i++)
		ok = get32(data + i * (4 + SECTOR)) < chip_size / SECTOR;
	for (i = 0; ok && i < n; i++) {
		const uint8_t *s = data + i * (4 + SECTOR);
		memcpy(chip + get32(s) * SECTOR, s + 4, SECTOR);
		written[get32(s)] = 1;
	}
	free(data);
	printf("BMAdam: %s %s\n", path, ok ? "has what the game saved" : "can't be used");
	return ok;
}

void supercart_load(const char *path, uint32_t sum)
{
	const char *base = strrchr(path, '/'), *dot;
	char ending[24], spare[sizeof save_path + 4];
	struct dirent *e;
	int length;
	DIR *d;
	if (save_folder[0] == '\0' || chip == NULL)
		return;
	chip_sum = sum;
	base = base != NULL ? base + 1 : path;
	dot = strrchr(base, '.');
	length = dot != NULL ? (int) (dot - base) : (int) strlen(base);
	snprintf(ending, sizeof ending, "-%08x.sav", (unsigned) sum);
	snprintf(save_path, sizeof save_path, "%s/%.*s%s", save_folder, length < 200 ? length : 200,
	         base, ending);
	/* The cartridge may have had another name. */
	d = opendir(save_folder);
	while (d != NULL && (e = readdir(d)) != NULL) {
		size_t n = strlen(e->d_name), m = strlen(ending);
		if (n > m && strcasecmp(e->d_name + n - m, ending) == 0) {
			snprintf(save_path, sizeof save_path, "%s/%s", save_folder, e->d_name);
			break;
		}
	}
	if (d != NULL)
		closedir(d);
	/* The new one, if the power went between the two steps of replacing the old. */
	snprintf(spare, sizeof spare, "%s.new", save_path);
	if (!(access(save_path, F_OK) == 0 && read_save(save_path)) && access(spare, F_OK) == 0)
		read_save(spare);
}

static int write_save(void)
{
	static char temp[sizeof save_path + 4];
	uint32_t i, n = 0, size;
	uint8_t *data, *p;
	FILE *f;
	int ok;
	for (i = 0; i < SECTORS_MAX; i++)
		n += written[i];
	size = n * (4 + SECTOR);
	data = malloc(HEADER + size);
	if (data == NULL)
		return FALSE;
	p = data + HEADER;
	for (i = 0; i < SECTORS_MAX; i++)
		if (written[i]) {
			put32(p, i);
			memcpy(p + 4, chip + i * SECTOR, SECTOR);
			p += 4 + SECTOR;
		}
	memcpy(data, "BMADAMSC", 8);
	put32(data + 8, 1);
	put32(data + 12, chip_sum);
	put32(data + 16, n);
	put32(data + 20, (uint32_t) crc32(0, data + HEADER, size));

	snprintf(temp, sizeof temp, "%s.new", save_path);
	ok = (mkdir(save_folder, 0777) == 0 || errno == EEXIST) && (f = fopen(temp, "wb")) != NULL;
	if (ok) {
		ok = fwrite(data, 1, HEADER + size, f) == HEADER + size;
		if (fclose(f) != 0)
			ok = FALSE;
		if (!ok)
			unlink(temp);
	}
	free(data);
	if (!ok)
		return FALSE;
	unlink(save_path);          /* FatFs doesn't rename over a file */
	return rename(temp, save_path) == 0;
}

int supercart_save(int now)
{
	if (!unsaved || (still_writing && !now)) {
		still_writing = FALSE;
		return 0;
	}
	unsaved = still_writing = FALSE;
	if (save_path[0] == '\0')
		return 0;
	if (!write_save()) {
		printf("BMAdam: cannot write %s\n", save_path);
		return -1;
	}
	printf("BMAdam: what the game saved is in %s\n", save_path);
	return 0;
}
