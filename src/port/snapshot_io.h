/*
 * snapshot_io.h - what a snapshot is made of (snapshots.c): one function for each
 * part of the machine goes through its state, and that counts it, writes it or
 * reads it back, so that the three can't differ.
 *
 * Numbers are least significant byte first and as wide as in the program: only for
 * types that are as wide on every Pi (so not long, nor pointers).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_SNAPSHOT_IO_H_
#define BMADAM_SNAPSHOT_IO_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum { SNAPSHOT_SIZE, SNAPSHOT_SAVE, SNAPSHOT_LOAD };

struct snapshot_io {
	int way;
	uint8_t *data;          /* NULL for SNAPSHOT_SIZE */
	uint32_t at;            /* the size so far; the caller has made sure of the room */
	uint32_t version;       /* of the snapshot */
};

static inline void snapshot_bytes(struct snapshot_io *io, void *p, uint32_t n)
{
	if (io->way == SNAPSHOT_SAVE)
		memcpy(io->data + io->at, p, n);
	else if (io->way == SNAPSHOT_LOAD)
		memcpy(p, io->data + io->at, n);
	io->at += n;
}

static inline void snapshot_number(struct snapshot_io *io, void *p, uint32_t size)
{
	uint8_t *b = io->data != NULL ? io->data + io->at : NULL;
	uint64_t v = 0;
	uint32_t i;
	uint8_t v8;
	uint16_t v16;
	uint32_t v32;
	io->at += size;
	if (io->way == SNAPSHOT_SAVE) {
		switch (size) {
		case 1: memcpy(&v8, p, 1); v = v8; break;
		case 2: memcpy(&v16, p, 2); v = v16; break;
		case 4: memcpy(&v32, p, 4); v = v32; break;
		default: memcpy(&v, p, 8); break;
		}
		for (i = 0; i < size; i++)
			b[i] = (uint8_t) (v >> (8 * i));
	} else if (io->way == SNAPSHOT_LOAD) {
		for (i = 0; i < size; i++)
			v |= (uint64_t) b[i] << (8 * i);
		switch (size) {
		case 1: v8 = (uint8_t) v; memcpy(p, &v8, 1); break;
		case 2: v16 = (uint16_t) v; memcpy(p, &v16, 2); break;
		case 4: v32 = (uint32_t) v; memcpy(p, &v32, 4); break;
		default: memcpy(p, &v, 8); break;
		}
	}
}

/* A number, an array of bytes, an array of numbers. */
#define SNAP(io, x) snapshot_number(io, (void *) &(x), sizeof (x))
#define SNAP_BYTES(io, a) snapshot_bytes(io, (void *) (a), sizeof (a))
#define SNAP_NUMBERS(io, a) do { \
	unsigned snap_i; \
	for (snap_i = 0; snap_i < sizeof (a) / sizeof (a)[0]; snap_i++) \
		SNAP(io, (a)[snap_i]); \
} while (0)

#endif /* BMADAM_SNAPSHOT_IO_H_ */
