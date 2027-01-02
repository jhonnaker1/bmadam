/*
 * snapshots.c - the machine as it is, saved on the card to go on from later.
 *
 * A snapshot has everything that changes while the machine runs (core_state.c, and
 * machine.c's, h19.c's and f18a.c's own parts), the settings the machine was built
 * with and the names of its cartridge, disks and data packs. Those themselves, and
 * the ROMs, are not in it: check sums tell whether they are still the same. A disk
 * that has been written to since is the danger. A program that goes on with what it
 * knew of the disk's directory can spoil it, so that is asked about first. Hard
 * drives are too big to check, so with one it is always asked.
 *
 * The file (numbers least significant byte first):
 *   0  "BMADAMSN"
 *   8  32 bits: the format's version
 *   12 32 bits: the size of the rest, unpacked
 *   16 32 bits: its CRC-32
 *   20 the rest, as zlib's compress() packs it:
 *        32 bits: how many settings (setup_keys[] below), each 16 bits of length
 *          and its text
 *        32 bits each: the check sums of OS 7, EOS, SmartWriter, the cartridge and
 *          what is in each drive, and the expansion ROM (0 for none)
 *        adam_state()
 * Anything that changes what is in it needs another VERSION: older ones are refused.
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

#include "adam_machine.h"
#include "bmadam.h"
#include "osd.h"
#include "printer.h"
#include "profiles.h"
#include "screen_capture.h"
#include "snapshot_io.h"
#include "snapshots.h"

#if defined(BMADAM_HOST_LIBC) && !defined(BMADAM_DESKTOP)     /* as in machine.c */
FILE *__wrap_fopen(const char *path, const char *mode);
#define fopen __wrap_fopen
#endif

#define VERSION 5                   /* 2: the modem, 3: the 80-column unit's ANSI, 4: the
                                       expansion ROM, 5: Super Game Cartridges */
#define FIRST_VERSION 1             /* that can still be read */
#define HEADER 20
#define RAW_MAX (8u << 20)          /* more than any can have */

/* The settings a machine is built from. A ColecoVision has no drives, so its
   snapshot leaves those out. */
#define CARTRIDGE 7
#define FIRST_DRIVE 8
#define FIRST_HARD (FIRST_DRIVE + ADAM_DRIVES)
#define EXPANSION (FIRST_HARD + ADAM_HARD_DRIVES)      /* from version 4 */
#define SETUP_KEYS (EXPANSION + 1)
#define VALUE_SIZE 600
static const char *const setup_keys[] = {
	"colecovision", "sgm", "memory_expander", "clock", "synthesizer", "video_chip",
	"columns80", "cartridge", "disk1", "disk2", "disk3", "disk4", "datapack", "datapack2",
	"harddisk1", "harddisk2", "expansion_rom"
};
_Static_assert(sizeof setup_keys / sizeof setup_keys[0] == SETUP_KEYS, "setup_keys");

#define SUMS (5 + ADAM_DRIVES)
#define SUM_CARTRIDGE 3
#define SUM_DRIVES 4
#define SUM_EXPANSION (SUM_DRIVES + ADAM_DRIVES)      /* from version 4 */

struct setup {
	uint32_t n;                 /* of the settings */
	char value[SETUP_KEYS][VALUE_SIZE];
	uint32_t sums[SUMS];
};

/* The one opened, and the machine's now. */
static uint8_t *raw;
static uint32_t raw_size, raw_version, state_at;
static struct setup wanted, now;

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

static const char *base_name(const char *path)
{
	const char *slash = strrchr(path, '/');
	return slash != NULL ? slash + 1 : path;
}

/* ---- What the machine is made of ---------------------------------------------- */

static void rom_sums(uint32_t sums[SUMS], int cv)
{
	struct bmadam_roms roms;
	bmadam_roms_find(&roms);
	sums[0] = roms.os7 != NULL ? (uint32_t) crc32(0, roms.os7, 0x2000) : 0;
	sums[1] = !cv && roms.eos != NULL ? (uint32_t) crc32(0, roms.eos, 0x2000) : 0;
	sums[2] = !cv && roms.writer != NULL ? (uint32_t) crc32(0, roms.writer, 0x8000) : 0;
}

static void settings_now(struct setup *s)
{
	const struct adam_settings *m = adam_settings_now();
	int i;
	memset(s, 0, sizeof *s);
	s->n = m->colecovision ? FIRST_DRIVE : SETUP_KEYS;
	snprintf(s->value[0], VALUE_SIZE, "%d", m->colecovision != 0);
	snprintf(s->value[1], VALUE_SIZE, "%d", m->sgm != 0);
	snprintf(s->value[2], VALUE_SIZE, "%d", m->memory_expander);
	snprintf(s->value[3], VALUE_SIZE, "%d", m->clock != 0);
	snprintf(s->value[4], VALUE_SIZE, "%d", m->synthesizer != 0);
	snprintf(s->value[5], VALUE_SIZE, "%s", m->f18a ? "f18a" : "tms9928a");
	snprintf(s->value[6], VALUE_SIZE, "%s", bmadam_columns80_value(m->columns80));
	snprintf(s->value[CARTRIDGE], VALUE_SIZE, "%s", adam_cartridge_path());
	if (m->colecovision)
		return;
	for (i = 0; i < ADAM_DRIVES; i++)
		snprintf(s->value[FIRST_DRIVE + i], VALUE_SIZE, "%s", adam_media_path(i));
	for (i = 0; i < ADAM_HARD_DRIVES; i++)
		snprintf(s->value[FIRST_HARD + i], VALUE_SIZE, "%s", adam_hard_drive_path(i));
	snprintf(s->value[EXPANSION], VALUE_SIZE, "%s", adam_expansion_rom_path());
}

/* Goes through S as adam_state() goes through the machine. FALSE if what is loaded
   makes no sense. */
static int setup_io(struct snapshot_io *io, struct setup *s, uint32_t size)
{
	uint32_t i;
	SNAP(io, s->n);
	if (s->n != FIRST_DRIVE && s->n != (io->version >= 4 ? SETUP_KEYS : EXPANSION))
		return FALSE;
	for (i = 0; i < s->n; i++) {
		uint16_t len = (uint16_t) strlen(s->value[i]);
		SNAP(io, len);
		if (len >= VALUE_SIZE || (io->way == SNAPSHOT_LOAD && io->at + len > size))
			return FALSE;
		snapshot_bytes(io, s->value[i], len);
		if (io->way == SNAPSHOT_LOAD)
			s->value[i][len] = '\0';
	}
	for (i = 0; i < (io->version >= 4 ? SUMS : SUM_EXPANSION); i++)
		SNAP(io, s->sums[i]);
	/* An older one had no expansion ROM: S, all 0 before, says so. */
	if (s->n == EXPANSION)
		s->n = SETUP_KEYS;
	return TRUE;
}

/* ---- Saving --------------------------------------------------------------------- */

static int write_file(const char *path, const uint8_t *data, size_t size)
{
	FILE *f = fopen(path, "wb");
	int ok;
	if (f == NULL)
		return FALSE;
	ok = fwrite(data, 1, size, f) == size;
	if (fclose(f) != 0)
		ok = FALSE;
	if (!ok)
		unlink(path);
	return ok;
}

/* The snapshot as a file has it, or NULL without the memory for it. */
static uint8_t *pack(size_t *size)
{
	struct snapshot_io io = {SNAPSHOT_SIZE, NULL, 0, VERSION};
	uint8_t *plain, *packed;
	uLongf n;
	int i;

	settings_now(&now);
	rom_sums(now.sums, adam_is_colecovision());
	now.sums[SUM_CARTRIDGE] = adam_cartridge_sum();
	adam_media_flush();
	for (i = 0; i < ADAM_DRIVES && now.n == SETUP_KEYS; i++)
		now.sums[SUM_DRIVES + i] = adam_media_sum(i);
	if (now.n == SETUP_KEYS)
		now.sums[SUM_EXPANSION] = adam_expansion_rom_sum();

	setup_io(&io, &now, 0);
	adam_state(&io);
	n = compressBound(io.at);
	plain = malloc(io.at);
	packed = malloc(HEADER + n);
	if (plain == NULL || packed == NULL)
		goto fail;
	io = (struct snapshot_io) {SNAPSHOT_SAVE, plain, 0, VERSION};
	setup_io(&io, &now, 0);
	adam_state(&io);
	if (compress2(packed + HEADER, &n, plain, io.at, 1) != Z_OK)
		goto fail;
	memcpy(packed, "BMADAMSN", 8);
	put32(packed + 8, VERSION);
	put32(packed + 12, io.at);
	put32(packed + 16, (uint32_t) crc32(0, plain, io.at));
	free(plain);
	*size = HEADER + n;
	return packed;
fail:
	free(plain);
	free(packed);
	return NULL;
}

int bmadam_snapshot_save(char *name, size_t name_size, char *why, size_t why_size)
{
	char folder[256], path[512], temp[520], label[BMADAM_CAPTURE_LABEL_MAX];
	unsigned number;
	uint8_t *data;
	size_t size;
	int ok;

	if (!adam_running()) {
		snprintf(why, why_size, "The machine isn't running.");
		return FALSE;
	}
	bmadam_card_path(folder, sizeof folder, SNAPSHOT_FOLDER, "");
	folder[strlen(folder) - 1] = '\0';   /* the / at the end */
	snprintf(why, why_size, BMADAM_CANNOT_WRITE);
	if (mkdir(folder, 0777) != 0 && errno != EEXIST)
		return FALSE;
	number = bmadam_next_file_number(folder);
	if (number == 0 || number > BMADAM_CAPTURE_NUMBER_MAX)
		return FALSE;
	bmadam_media_label(label);
	snprintf(name, name_size, "%0*u-%s.%s", BMADAM_CAPTURE_NUMBER_WIDTH, number, label,
	         SNAPSHOT_EXT);
	snprintf(path, sizeof path, "%s/%s", folder, name);
	snprintf(temp, sizeof temp, "%s.new", path);
	data = pack(&size);
	if (data == NULL) {
		snprintf(why, why_size, "There isn't enough memory for a snapshot.");
		return FALSE;
	}
	/* Under its name only once it is whole. */
	ok = write_file(temp, data, size);
	free(data);
	if (ok && rename(temp, path) != 0) {
		unlink(temp);
		ok = FALSE;
	}
	if (ok)
		printf("Snapshot saved: %s (%u bytes)\n", path, (unsigned) size);
	else
		printf("Snapshot: cannot write %s\n", path);
	return ok;
}

static int key_pending;

void bmadam_snapshot_key(void)
{
	key_pending = TRUE;
}

void bmadam_do_snapshot(void)
{
	char name[BMADAM_CAPTURE_FILENAME_MAX + 2], why[160], text[BMADAM_CAPTURE_FILENAME_MAX + 16];
	if (!key_pending)
		return;
	key_pending = FALSE;
	if (bmadam_snapshot_save(name, sizeof name, why, sizeof why)) {
		snprintf(text, sizeof text, "Snapshot: %s", name);
		osd_notify(text);
	} else {
		osd_notify("The snapshot failed");
	}
}

int bmadam_snapshot_latest(char *path, size_t size)
{
	char folder[256], best[256] = "";
	struct dirent *e;
	DIR *d;
	bmadam_card_path(folder, sizeof folder, SNAPSHOT_FOLDER, "");
	folder[strlen(folder) - 1] = '\0';
	d = opendir(folder);
	if (d == NULL)
		return FALSE;
	/* The numbers are all as wide: the last by name is the newest. */
	while ((e = readdir(d)) != NULL) {
		const char *dot = strrchr(e->d_name, '.');
		if (dot != NULL && strcasecmp(dot + 1, SNAPSHOT_EXT) == 0
		    && strspn(e->d_name, "0123456789") == BMADAM_CAPTURE_NUMBER_WIDTH
		    && strcasecmp(e->d_name, best) > 0)
			snprintf(best, sizeof best, "%s", e->d_name);
	}
	closedir(d);
	if (best[0] == '\0')
		return FALSE;
	bmadam_card_path(path, (unsigned) size, SNAPSHOT_FOLDER, best);
	return TRUE;
}

/* ---- Going back to one ------------------------------------------------------------ */

void bmadam_snapshot_close(void)
{
	free(raw);
	raw = NULL;
}

/* The file into raw, unpacked and checked. */
static int read_file(const char *path, char *why, size_t why_size)
{
	uint8_t head[HEADER], *packed = NULL;
	FILE *f = fopen(path, "rb");
	uLongf n;
	long size;
	int ok = FALSE;

	snprintf(why, why_size, "The file can't be read.");
	if (f == NULL)
		return FALSE;
	fseek(f, 0, SEEK_END);
	size = ftell(f) - HEADER;
	fseek(f, 0, SEEK_SET);
	if (size <= 0 || fread(head, 1, HEADER, f) != HEADER || memcmp(head, "BMADAMSN", 8) != 0) {
		snprintf(why, why_size, "That isn't one of " BMADAM_NAME "'s snapshots.");
		goto out;
	}
	raw_version = get32(head + 8);
	if (raw_version < FIRST_VERSION || raw_version > VERSION) {
		snprintf(why, why_size, "It was made by another version of " BMADAM_NAME ", which had "
		         "something else in its snapshots.");
		goto out;
	}
	raw_size = get32(head + 12);
	snprintf(why, why_size, "The file is damaged.");
	if (raw_size > RAW_MAX || size > (long) compressBound(RAW_MAX))
		goto out;
	packed = malloc((size_t) size);
	raw = malloc(raw_size);
	if (packed == NULL || raw == NULL) {
		snprintf(why, why_size, "There isn't enough memory for it.");
		goto out;
	}
	n = raw_size;
	ok = fread(packed, 1, (size_t) size, f) == (size_t) size
	     && uncompress(raw, &n, packed, (uLong) size) == Z_OK && n == raw_size
	     && (uint32_t) crc32(0, raw, raw_size) == get32(head + 16);
out:
	fclose(f);
	free(packed);
	return ok;
}

/* A file's check sum. FALSE if it isn't there. */
static int file_sum(const char *path, uint32_t *sum)
{
	static uint8_t buf[16384];
	FILE *f = fopen(path, "rb");
	uLong s = 0;
	size_t n;
	if (f == NULL)
		return FALSE;
	while ((n = fread(buf, 1, sizeof buf, f)) > 0)
		s = crc32(s, buf, (uInt) n);
	fclose(f);
	*sum = (uint32_t) s;
	return TRUE;
}

/* The drive PATH is in now, or -1. */
static int drive_of(const char *path)
{
	int i;
	for (i = 0; i < ADAM_DRIVES; i++)
		if (strcmp(path, adam_media_path(i)) == 0)
			return i;
	return -1;
}

enum snapshot_answer bmadam_snapshot_open(const char *path, char *why, size_t why_size)
{
	struct snapshot_io io;
	enum snapshot_answer answer = SNAPSHOT_YES;
	uint32_t roms[SUMS], sum;
	int cv, i;

	bmadam_snapshot_close();
	if (!read_file(path, why, why_size))
		return SNAPSHOT_NO;
	io = (struct snapshot_io) {SNAPSHOT_LOAD, raw, 0, raw_version};
	memset(&wanted, 0, sizeof wanted);
	/* Its size is only as sure as the check sum: a file made to be wrong isn't. */
	if (raw_size < 4 + SETUP_KEYS * 2 + SUMS * 4 || !setup_io(&io, &wanted, raw_size)
	    || io.at > raw_size) {
		snprintf(why, why_size, "The file is damaged.");
		return SNAPSHOT_NO;
	}
	state_at = io.at;

	cv = wanted.value[0][0] == '1';
	rom_sums(roms, cv);
	if (memcmp(roms, wanted.sums, 3 * sizeof roms[0]) != 0) {
		snprintf(why, why_size, "It was made with other ROMs than those in the roms folder.");
		return SNAPSHOT_NO;
	}
	path = wanted.value[CARTRIDGE];
	if (path[0] != '\0') {
		if (strcmp(path, adam_cartridge_path()) == 0)
			sum = adam_cartridge_sum();
		else if (!file_sum(path, &sum)) {
			snprintf(why, why_size, "Its cartridge isn't there: %s", path);
			return SNAPSHOT_NO;
		}
		if (sum != wanted.sums[SUM_CARTRIDGE]) {
			snprintf(why, why_size, "Its cartridge is another now: %s", path);
			return SNAPSHOT_NO;
		}
	}
	if (cv)
		return SNAPSHOT_YES;
	path = wanted.value[EXPANSION];
	if (path[0] != '\0') {
		if (strcmp(path, adam_expansion_rom_path()) == 0)
			sum = adam_expansion_rom_sum();
		else if (!file_sum(path, &sum)) {
			snprintf(why, why_size, "Its expansion ROM isn't there: %s", path);
			return SNAPSHOT_NO;
		}
		if (sum != wanted.sums[SUM_EXPANSION]) {
			snprintf(why, why_size, "Its expansion ROM is another now: %s", path);
			return SNAPSHOT_NO;
		}
	}
	adam_media_flush();
	for (i = 0; i < ADAM_DRIVES; i++) {
		int in;
		path = wanted.value[FIRST_DRIVE + i];
		if (path[0] == '\0')
			continue;
		in = drive_of(path);
		if (in >= 0)
			sum = adam_media_sum(in);
		else if (!file_sum(path, &sum)) {
			snprintf(why, why_size, "Its %s isn't there: %s",
			         i < ADAM_TAPE_DRIVE ? "disk" : "data pack", path);
			return SNAPSHOT_NO;
		}
		if (sum != wanted.sums[SUM_DRIVES + i] && answer == SNAPSHOT_YES) {
			snprintf(why, why_size, "%s has changed since. A program that goes on as if it "
			         "hadn't can spoil what is on it. Go on?", base_name(path));
			answer = SNAPSHOT_ASK;
		}
	}
	for (i = 0; i < ADAM_HARD_DRIVES; i++) {
		struct stat st;
		path = wanted.value[FIRST_HARD + i];
		if (path[0] == '\0')
			continue;
		if (strcmp(path, adam_hard_drive_path(0)) != 0
		    && strcmp(path, adam_hard_drive_path(1)) != 0 && stat(path, &st) != 0) {
			snprintf(why, why_size, "Its hard drive isn't there: %s", path);
			return SNAPSHOT_NO;
		}
		if (answer == SNAPSHOT_YES) {
			snprintf(why, why_size, "It has a hard drive. If anything was saved there since, "
			         "going back can spoil what is on it. Go on?");
			answer = SNAPSHOT_ASK;
		}
	}
	return answer;
}

/* The machine and what is in it, as the snapshot has them. */
static int build(void)
{
	uint32_t i;
	int same;
	settings_now(&now);
	same = now.n == wanted.n;
	for (i = 0; same && i < now.n; i++)
		same = strcmp(now.value[i], wanted.value[i]) == 0;
	if (same)
		return TRUE;
	for (i = 0; i < wanted.n; i++)
		if (strcmp(bmadam_option(setup_keys[i], ""), wanted.value[i]) != 0)
			bmadam_save_setting(setup_keys[i], wanted.value[i]);
	bmadam_profile_changed();
	if (!adam_running())
		return FALSE;
	settings_now(&now);
	for (i = 0; i < wanted.n; i++)
		if (strcmp(now.value[i], wanted.value[i]) != 0)
			return FALSE;
	return now.n == wanted.n;
}

int bmadam_snapshot_restore(char *why, size_t why_size)
{
	struct snapshot_io io = {SNAPSHOT_SIZE, NULL, 0, raw_version};
	if (raw == NULL)
		return FALSE;
	if (!build()) {
		snprintf(why, why_size, "The machine it is of can't be built again.");
		return FALSE;
	}
	adam_state(&io);
	if (io.at != raw_size - state_at) {
		snprintf(why, why_size, "It doesn't fit the machine it is of.");
		return FALSE;
	}
	bmadam_release_keys();
	bmadam_new_program();
	bmadam_printer_finish();
	io = (struct snapshot_io) {SNAPSHOT_LOAD, raw + state_at, 0, raw_version};
	adam_state(&io);
	printf("BMAdam: went back to a snapshot\n");
	return TRUE;
}
