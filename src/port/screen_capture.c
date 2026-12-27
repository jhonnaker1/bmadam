/*
 * screen_capture.c - PNG captures of the ADAM's picture.
 *
 * Shift+F12 (input.c) or the web UI's button saves the picture with its
 * border as screen.c draws it, doubled, before the display's scaling,
 * filters and messages, as the next number in the card's screencaptures
 * folder. Files there are never overwritten.
 *
 * From BMAtariST; the files' names and the web UI's requests are BMA800XL's.
 * The TMS9928A has 16 colours, so two pixels fit in a byte and the whole picture
 * in 134 KB: the PNGs are written without compression, which needs no zlib.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "adam_machine.h"
#include "bmadam.h"
#include "osd.h"
#include "screen_capture.h"

#define CAPTURE_FOLDER "screencaptures"

/* ---- PNG ---------------------------------------------------------------------- */

/* Each of the ADAM's pixels is SCALE x SCALE, as on the display. */
#define SCALE 2
#define PNG_W (BMADAM_PICTURE_W * SCALE)
#define PNG_H (BMADAM_PICTURE_H * SCALE)
/* A line: its filter byte (0: none), then two pixels to a byte. */
#define LINE_BYTES (1 + PNG_W / 2)
#define RAW_BYTES (LINE_BYTES * PNG_H)
/* Deflate's stored blocks hold up to 65535 bytes, after 5 of their own. */
#define BLOCK_BYTES 65535
#define BLOCKS ((RAW_BYTES + BLOCK_BYTES - 1) / BLOCK_BYTES)

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v >> 24;
	p[1] = v >> 16;
	p[2] = v >> 8;
	p[3] = v;
}

static uint32_t crc_table[256];

static uint32_t crc(uint32_t c, const uint8_t *data, size_t size)
{
	if (crc_table[1] == 0) {
		uint32_t n, v;
		int k;
		for (n = 0; n < 256; n++) {
			for (v = n, k = 0; k < 8; k++)
				v = v & 1 ? 0xedb88320u ^ (v >> 1) : v >> 1;
			crc_table[n] = v;
		}
	}
	while (size-- > 0)
		c = crc_table[(c ^ *data++) & 0xff] ^ (c >> 8);
	return c;
}

static int write_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t size)
{
	uint8_t head[8], tail[4];
	put32(head, size);
	memcpy(head + 4, type, 4);
	put32(tail, ~crc(crc(0xffffffffu, head + 4, 4), data, size));
	return fwrite(head, 1, 8, f) == 8
	       && (size == 0 || fwrite(data, 1, size, f) == size)
	       && fwrite(tail, 1, 4, f) == 4;
}

/* The picture's lines, two pixels to a byte, as an uncompressed zlib stream.
   Returns its size, or 0 if there is no picture. */
static uint32_t pack_picture(uint8_t *out)
{
	uint8_t pixels[BMADAM_PICTURE_W], line[LINE_BYTES];
	uint32_t a = 1, b = 0, left = RAW_BYTES, block = 0;
	uint8_t *p = out;
	int y, x, i;

	*p++ = 0x78;    /* zlib's header */
	*p++ = 0x01;
	for (y = 0; y < PNG_H; y++) {
		if (y % SCALE == 0) {
			if (!bmadam_screen_line(y / SCALE, pixels))
				return 0;
			line[0] = 0;
			for (x = 0; x < BMADAM_PICTURE_W; x++)
				line[1 + x] = (uint8_t) ((pixels[x] & 15) * 0x11);
		}
		for (i = 0; i < LINE_BYTES; i++) {
			if (block == 0) {
				block = left < BLOCK_BYTES ? left : BLOCK_BYTES;
				left -= block;
				*p++ = left == 0;       /* the last block? */
				*p++ = block;
				*p++ = block >> 8;
				*p++ = ~block;
				*p++ = ~block >> 8;
			}
			*p++ = line[i];
			block--;
			a = (a + line[i]) % 65521;
			b = (b + a) % 65521;
		}
	}
	put32(p, b << 16 | a);          /* Adler-32 */
	return p + 4 - out;
}
_Static_assert(SCALE == 2, "pack_picture(): two pixels of the same colour to a byte");

static int write_png(FILE *f)
{
	static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
	static uint8_t packed[2 + BLOCKS * 5 + RAW_BYTES + 4];
	uint8_t header[13], palette[16][3];
	uint32_t size = pack_picture(packed);

	if (size == 0)
		return FALSE;
	bmadam_screen_palette(palette);
	put32(header, PNG_W);
	put32(header + 4, PNG_H);
	header[8] = 4;          /* bits */
	header[9] = 3;          /* with a palette */
	header[10] = header[11] = header[12] = 0;
	return fwrite(signature, 1, 8, f) == 8
	       && write_chunk(f, "IHDR", header, sizeof header)
	       && write_chunk(f, "PLTE", palette[0], sizeof palette)
	       && write_chunk(f, "IDAT", packed, size)
	       && write_chunk(f, "IEND", NULL, 0);
}

/* ---- File names ------------------------------------------------------------- */

/* The end of NAME (up to END) without its extension. */
static const char *without_extension(const char *name, const char *end)
{
	const char *p;
	for (p = end; p > name + 1; p--)
		if (p[-1] == '.')
			return p - 1;
	return end;
}

/* The name of the cartridge, or else of the disk in drive 1 or the data pack:
   in lower case letters, digits and hyphens; "adam" or "colecovision" without
   any. An ADAM that isn't running its cartridge is named after the disk. */
void bmadam_media_label(char label[BMADAM_CAPTURE_LABEL_MAX])
{
	int cv = adam_is_colecovision();
	const char *path = cv || adam_game_mode() ? adam_cartridge_path() : "";
	const char *base, *end;
	int len = 0, separator = FALSE;

	if (path[0] == '\0' && !cv)
		path = adam_media_path(0);
	if (path[0] == '\0' && !cv)
		path = adam_media_path(ADAM_TAPE_DRIVE);
	base = strrchr(path, '/');
	base = base != NULL ? base + 1 : path;
	end = without_extension(base, base + strlen(base));
	for (; base < end; base++) {
		char c = *base;
		if (c >= 'A' && c <= 'Z')
			c += 'a' - 'A';
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) {
			separator = len > 0;
			continue;
		}
		if (len + separator + 1 >= BMADAM_CAPTURE_LABEL_MAX)
			break;
		if (separator)
			label[len++] = '-';
		label[len++] = c;
		separator = FALSE;
	}
	label[len] = '\0';
	if (len == 0)
		strcpy(label, cv ? "colecovision" : "adam");
}

/* The number NAME starts with, or 0 if it isn't a capture's. */
static unsigned capture_number(const char *name)
{
	unsigned n = 0;
	int i;
	for (i = 0; i < BMADAM_CAPTURE_NUMBER_WIDTH; i++) {
		if (name[i] < '0' || name[i] > '9')
			return 0;
		n = n * 10 + (name[i] - '0');
	}
	return name[i] == '-' ? n : 0;
}

/* One more than the highest number in the folder, or 0 if it can't be read. */
unsigned bmadam_next_file_number(const char *folder)
{
	unsigned highest = 0;
	struct dirent *e;
	DIR *dir = opendir(folder);
	if (dir == NULL) {
		printf("Cannot open %s: %s\n", folder, strerror(errno));
		return 0;
	}
	while ((e = readdir(dir)) != NULL) {
		unsigned n = capture_number(e->d_name);
		if (n > highest)
			highest = n;
	}
	closedir(dir);
	return highest + 1;
}

/* ---- Captures ----------------------------------------------------------------- */

/* Saves the picture; NAME is the file's. */
static int save_capture(char name[BMADAM_CAPTURE_FILENAME_MAX])
{
	char folder[256], path[256 + BMADAM_CAPTURE_FILENAME_MAX];
	char label[BMADAM_CAPTURE_LABEL_MAX];
	uint8_t line[BMADAM_PICTURE_W];
	unsigned number;
	int written, closed;
	FILE *f;

	if (!bmadam_screen_line(0, line))
		return FALSE;
	bmadam_card_path(folder, sizeof folder, CAPTURE_FOLDER, "");
	folder[strlen(folder) - 1] = '\0';   /* the / at the end */
	if (mkdir(folder, 0777) != 0 && errno != EEXIST) {
		printf("Screen capture: cannot create %s: %s\n", folder, strerror(errno));
		return FALSE;
	}
	/* The folder is read each time: the web UI can change it. */
	number = bmadam_next_file_number(folder);
	if (number == 0)
		return FALSE;
	if (number > BMADAM_CAPTURE_NUMBER_MAX) {
		printf("Screen capture: no numbers left in %s\n", folder);
		return FALSE;
	}
	bmadam_media_label(label);
	snprintf(name, BMADAM_CAPTURE_FILENAME_MAX, "%0*u-%s.png",
	         BMADAM_CAPTURE_NUMBER_WIDTH, number, label);
	snprintf(path, sizeof path, "%s/%s", folder, name);
	f = fopen(path, "wb");
	if (f == NULL) {
		printf("Screen capture: cannot create %s: %s\n", path, strerror(errno));
		return FALSE;
	}
	written = write_png(f);
	closed = fclose(f) == 0;
	if (!written || !closed) {
		printf("Screen capture: cannot write %s\n", path);
		unlink(path);
		return FALSE;
	}
	printf("Screen capture saved: %s\n", path);
	return TRUE;
}

static int key_pending;

void bmadam_capture_key(void)
{
	key_pending = TRUE;
}

/* The web UI's request, from BMA800XL: it is made and collected on core 0
   and done on the emulator's. */
enum {
	STATE_IDLE, STATE_QUEUED, STATE_SAVING, STATE_SAVED, STATE_FAILED, STATE_ABANDONED
};
static int web_state;
static char web_name[BMADAM_CAPTURE_FILENAME_MAX];

static int change_state(int from, int to)
{
	return __atomic_compare_exchange_n(&web_state, &from, to, 0,
	                                   __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

int bmadam_request_screen_capture(void)
{
	return change_state(STATE_IDLE, STATE_QUEUED);
}

enum bmadam_capture_result
bmadam_screen_capture_result(char name[BMADAM_CAPTURE_FILENAME_MAX], int timeout)
{
	for (;;) {
		int state = __atomic_load_n(&web_state, __ATOMIC_ACQUIRE);
		if (state == STATE_SAVED || state == STATE_FAILED) {
			if (state == STATE_SAVED)
				strcpy(name, web_name);
			__atomic_store_n(&web_state, STATE_IDLE, __ATOMIC_RELEASE);
			return state == STATE_SAVED ? BMADAM_CAPTURE_SAVED
			                            : BMADAM_CAPTURE_FAILED;
		}
		if (!timeout)
			return BMADAM_CAPTURE_PENDING;
		if (state == STATE_IDLE || state == STATE_ABANDONED
		    || (state == STATE_QUEUED && change_state(state, STATE_IDLE))
		    || (state == STATE_SAVING && change_state(state, STATE_ABANDONED)))
			return BMADAM_CAPTURE_TIMED_OUT;
	}
}

void bmadam_refuse_captures(void)
{
	key_pending = FALSE;
	if (change_state(STATE_QUEUED, STATE_SAVING)
	    && !change_state(STATE_SAVING, STATE_FAILED))
		__atomic_store_n(&web_state, STATE_IDLE, __ATOMIC_RELEASE);
}

void bmadam_do_captures(void)
{
	char name[BMADAM_CAPTURE_FILENAME_MAX], text[BMADAM_CAPTURE_FILENAME_MAX + 8];
	int web = change_state(STATE_QUEUED, STATE_SAVING), saved;
	if (!web && !key_pending)
		return;
	key_pending = FALSE;
	saved = save_capture(name);
	if (saved)
		snprintf(text, sizeof text, "Saved: %s", name);
	osd_notify(saved ? text : "Screen capture failed");
	if (web) {
		if (saved)
			strcpy(web_name, name);
		/* Given up on meanwhile: nobody collects it. */
		if (!change_state(STATE_SAVING, saved ? STATE_SAVED : STATE_FAILED))
			__atomic_store_n(&web_state, STATE_IDLE, __ATOMIC_RELEASE);
	}
}
