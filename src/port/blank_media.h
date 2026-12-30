/*
 * blank_media.h - new, empty disks and data packs, for BMAdam's menu and its
 * web UI. No other part of BMAdam is needed for it.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_BLANK_MEDIA_H_
#define BMADAM_BLANK_MEDIA_H_

#ifdef __cplusplus
extern "C" {
#endif

struct blank_kind {
	const char *id;      /* for the web UI's requests */
	const char *label;   /* for people */
	const char *ext;     /* the image's: ".dsk" or ".ddp" */
	unsigned blocks;     /* of 1K */
	unsigned directory;  /* blocks of EOS directory; 0: a CP/M one */
};

/* What can be made, up to one with no id. */
extern const struct blank_kind blank_kinds[];
/* The one with this id, or NULL. */
const struct blank_kind *blank_kind_find(const char *id);

/* An image is written BLANK_CHUNK bytes at a time, blocks / 4 of them. */
#define BLANK_CHUNK 4096
/* Fills DATA with chunk N. NAME is the volume's: the image's file name, with or
   without a folder and .dsk or .ddp. */
void blank_chunk(const struct blank_kind *kind, const char *name, unsigned n,
                 unsigned char data[BLANK_CHUNK]);

#ifdef __cplusplus
}
#endif

#endif /* BMADAM_BLANK_MEDIA_H_ */
