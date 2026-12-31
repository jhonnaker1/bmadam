/*
 * paper.c - the page in the printer card's printer, dot by dot.
 *
 * A page that a picture is printed on is saved as a picture: a PNG file in
 * printouts, beside the text files, of the whole page with its text, as it would
 * have come out of the printer. printer.c follows what the printer is sent and says
 * where its pins strike.
 *
 * The page is 8.5 inches wide, of which the head reaches the 8 in the middle, with
 * 360 dots to the inch both ways: as fine as the finest printer's, and the file says
 * so, so that it is printed again at its own size.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <zlib.h>

#include "bmadam.h"
#include "osd.h"
#include "paper.h"
#include "printer.h"
#include "screen_capture.h"

#define DPI 360
#define WIDTH (17 * DPI / 2)
#define EDGE (DPI / 4)                     /* beside what the head reaches */
/* A line is a byte that PNG puts before it (0: as it is), then a bit for each dot. */
#define LINE_BYTES (1 + (WIDTH + 7) / 8)
/* Below the page, the start of the next: the head is less than half an inch high. */
#define BELOW (DPI / 2)
#define LINES (PAPER_LENGTH_MAX / (PAPER_Y_INCH / DPI) + BELOW)

/* It is only there once something is printed: 3 MB. */
static uint8_t *paper;
static int no_memory;

static int lowest = -1;                    /* the lowest line with a dot */
static int lowest_picture = -1;            /* and with a picture's */
static int changed;                        /* since it was saved */
static int failed;
static char path[512];                     /* "" until it is saved */

/* How far a dot goes to each side, line by line from its middle. They overlap, so that
   a black area is black. */
static const struct {
	int reach;
	int8_t across[4];
} dots[] = {
	[PAPER_FINE] = {1, {1, 1}},
	[PAPER_LETTER] = {2, {2, 2, 1}},
	[PAPER_COARSE] = {3, {3, 3, 3, 2}},
};

void paper_dot(int x, int y, enum paper_dot size, int picture)
{
	int dy, reach = dots[size].reach;
	if (x < 0 || x >= PAPER_WIDTH || y < 0 || no_memory)
		return;
	if (paper == NULL) {
		paper = calloc(LINES, LINE_BYTES);
		if (paper == NULL) {
			no_memory = TRUE;
			printf("Printer card: no memory for pictures\n");
			return;
		}
	}
	x = EDGE + x / (PAPER_X_INCH / DPI);
	y = y / (PAPER_Y_INCH / DPI) + reach;
	if (y + reach >= LINES)
		return;
	for (dy = -reach; dy <= reach; dy++) {
		int across = dots[size].across[dy < 0 ? -dy : dy], i;
		uint8_t *line = paper + (size_t) (y + dy) * LINE_BYTES + 1;
		for (i = x - across; i <= x + across; i++)
			line[i >> 3] |= 0x80 >> (i & 7);
	}
	if (y + reach > lowest)
		lowest = y + reach;
	if (picture && y + reach > lowest_picture)
		lowest_picture = y + reach;
	changed = TRUE;
}

int paper_has_picture(void)
{
	return lowest_picture >= 0;
}

/* ---- The file ------------------------------------------------------------------ */

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v >> 24;
	p[1] = v >> 16;
	p[2] = v >> 8;
	p[3] = v;
}

static int write_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t size)
{
	uint8_t head[8], tail[4];
	uLong sum;
	put32(head, size);
	memcpy(head + 4, type, 4);
	sum = crc32(0, head + 4, 4);
	if (size > 0)
		sum = crc32(sum, data, size);
	put32(tail, (uint32_t) sum);
	return fwrite(head, 1, 8, f) == 8
	       && (size == 0 || fwrite(data, 1, size, f) == size)
	       && fwrite(tail, 1, 4, f) == 4;
}

static int write_png(FILE *f, const uint8_t *packed, uLong size, int lines)
{
	static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
	static const uint8_t palette[6] = {0xff, 0xff, 0xff, 0, 0, 0};
	uint8_t header[13] = {0}, scale[9];
	put32(header, WIDTH);
	put32(header + 4, (uint32_t) lines);
	header[8] = 1;          /* a bit a dot */
	header[9] = 3;          /* with a palette */
	put32(scale, DPI * 10000 / 254);        /* dots to the metre */
	put32(scale + 4, DPI * 10000 / 254);
	scale[8] = 1;
	return fwrite(signature, 1, 8, f) == 8
	       && write_chunk(f, "IHDR", header, sizeof header)
	       && write_chunk(f, "PLTE", palette, sizeof palette)
	       && write_chunk(f, "pHYs", scale, sizeof scale)
	       && write_chunk(f, "IDAT", packed, (uint32_t) size)
	       && write_chunk(f, "IEND", NULL, 0);
}

static int write_page(int lines)
{
	uLong plain = (uLong) lines * LINE_BYTES, size = compressBound(plain);
	uint8_t *packed = malloc(size);
	int ok;
	FILE *f;
	if (packed == NULL || compress2(packed, &size, paper, plain, 1) != Z_OK) {
		free(packed);
		errno = ENOMEM;
		return FALSE;
	}
	f = fopen(path, "wb");
	ok = f != NULL && write_png(f, packed, size, lines);
	if (f != NULL && fclose(f) != 0)
		ok = FALSE;
	free(packed);
	return ok;
}

int paper_save(int length)
{
	char text[80];
	int first = path[0] == '\0';
	if (!paper_has_picture() || !changed)
		return TRUE;
	if (failed)
		return FALSE;
	if ((first && !bmadam_printout_path(path, sizeof path, "png"))
	    || !write_page(length / (PAPER_Y_INCH / DPI))) {
		printf("Printer card: cannot write %s: %s\n", path, strerror(errno));
		osd_notify("The printed picture can't be saved");
		failed = TRUE;
		path[0] = '\0';
		return FALSE;
	}
	changed = FALSE;
	if (first) {
		printf("Printer card: a picture, saved to %s\n", path);
		snprintf(text, sizeof text, "Printed: %s", strrchr(path, '/') + 1);
		osd_notify(text);
	}
	return TRUE;
}

void paper_next(int length)
{
	int lines = length / (PAPER_Y_INCH / DPI);
	paper_save(length);
	if (paper != NULL && lowest >= 0) {
		/* What the head already struck below the page is on the next. */
		int below = lowest + 1 - lines;
		if (below > BELOW)
			below = BELOW;
		if (below > 0)
			memmove(paper, paper + (size_t) lines * LINE_BYTES,
			        (size_t) below * LINE_BYTES);
		else
			below = 0;
		memset(paper + (size_t) below * LINE_BYTES, 0,
		       (size_t) (lowest + 1 - below) * LINE_BYTES);
	}
	lowest = lowest >= lines ? lowest - lines : -1;
	lowest_picture = lowest_picture >= lines ? lowest_picture - lines : -1;
	changed = lowest_picture >= 0;
	failed = FALSE;
	path[0] = '\0';
}
