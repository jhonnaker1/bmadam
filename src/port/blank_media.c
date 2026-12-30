/*
 * blank_media.c - new, empty disks and data packs. See blank_media.h.
 *
 * What the ADAM's operating system (EOS) has on an empty one was seen by
 * having SmartBASIC's INIT make them, and on an unused Coleco data pack:
 *
 *   block 0   what the ADAM runs when it starts from it: here a jump to EOS's
 *             entry for SmartWriter, as INIT's
 *   block 1   the directory: entries of 26 bytes, first the volume's, then
 *             BOOT, DIRECTORY and BLOCKS LEFT, the rest 0
 *
 * CP/M needs E5H in its directory, wherever that is, so all of it is E5H but
 * the first block, which is in the tracks CP/M keeps for itself.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <string.h>

#include "blank_media.h"

const struct blank_kind blank_kinds[] = {
	{"disk160", "Disk, 160K", ".dsk", 160, 1},
	{"disk320", "Disk, 320K", ".dsk", 320, 2},
	{"disk720", "Disk, 720K", ".dsk", 720, 3},
	{"pack", "Data Pack, 256K", ".ddp", 256, 1},
	{"cpmdisk", "CP/M Disk, 160K", ".dsk", 160, 0},
	{"cpmpack", "CP/M Data Pack, 256K", ".ddp", 256, 0},
	{NULL, NULL, NULL, 0, 0}
};

const struct blank_kind *blank_kind_find(const char *id)
{
	const struct blank_kind *k;
	for (k = blank_kinds; k->id != NULL; k++)
		if (strcmp(k->id, id) == 0)
			return k;
	return NULL;
}

#define ENTRY 26
#define NAME 12

static void put16(unsigned char *p, unsigned v)
{
	p[0] = (unsigned char) v;
	p[1] = (unsigned char) (v >> 8);
}

/* An entry's name, ended by 3 and filled up with spaces. */
static void entry_name(unsigned char *e, const char *name, size_t len)
{
	if (len > NAME - 1)
		len = NAME - 1;
	memset(e, ' ', NAME);
	memcpy(e, name, len);
	e[len] = 3;
}

/* A file's: its attributes, first block, blocks and bytes in the last one. */
static void entry(unsigned char *e, const char *name, unsigned attributes, unsigned start,
                  unsigned blocks, unsigned used, unsigned last)
{
	entry_name(e, name, strlen(name));
	e[12] = (unsigned char) attributes;
	put16(e + 13, start);
	put16(e + 17, blocks);
	put16(e + 19, used);
	put16(e + 21, last);
}

static void volume(const struct blank_kind *kind, const char *name, unsigned char *block)
{
	const char *slash = strrchr(name, '/'), *dot;
	unsigned dir = kind->directory;
	if (slash != NULL)
		name = slash + 1;
	dot = strrchr(name, '.');
	entry_name(block, name, dot != NULL && dot > name ? (size_t) (dot - name) : strlen(name));
	block[12] = (unsigned char) (0x80 | dir);
	memcpy(block + 13, "\x55\xaa\x00\xff", 4);
	put16(block + 17, kind->blocks);
	entry(block + ENTRY, "BOOT", 0x88, 0, 1, 1, 3);
	entry(block + 2 * ENTRY, "DIRECTORY", 0xc8, 1, dir, dir, 1024);
	/* Coleco's data packs leave their last block out. */
	entry(block + 3 * ENTRY, "BLOCKS LEFT", 0x01, 1 + dir,
	      kind->blocks - 1 - dir - (kind->blocks == 256), 0, 0);
}

/* The sectors of 512 bytes in a disk image's track, as they are in the file: a
   disk drive's are 5:1 interleaved, and a data pack has none. */
static const unsigned char interleave[8] = {0, 5, 2, 7, 4, 1, 6, 3};

void blank_chunk(const struct blank_kind *kind, const char *name, unsigned n,
                 unsigned char data[BLANK_CHUNK])
{
	unsigned char block[1024];
	unsigned b, s;
	memset(data, kind->directory ? 0 : 0xe5, BLANK_CHUNK);
	if (n != 0)
		return;
	for (b = 0; b < (kind->directory ? 2 : 1); b++) {
		memset(block, 0, sizeof block);
		if (b == 0)
			memcpy(block, "\xc3\xe7\xfc", 3); /* JP FCE7H */
		else
			volume(kind, name, block);
		for (s = 0; s < 2; s++) {
			unsigned at = 2 * b + s;
			if (strcmp(kind->ext, ".dsk") == 0)
				at = interleave[at];
			memcpy(data + at * 512, block + s * 512, 512);
		}
	}
}
