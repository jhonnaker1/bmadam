/*
 * snapshots.h - the machine as it is, saved to go on from later (snapshots.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_SNAPSHOTS_H_
#define BMADAM_SNAPSHOTS_H_

#include <stddef.h>

#define SNAPSHOT_FOLDER "snapshots"
#define SNAPSHOT_EXT "snap"

/* All between frames, on the emulator's core. WHY gets the reason, for people. */

/* Saves one in the card's snapshots folder, under the next number and the name of what
   runs, which NAME gets. TRUE if it is there. */
int bmadam_snapshot_save(char *name, size_t name_size, char *why, size_t why_size);
/* The key (Ctrl+F12): one before the next frame, and a message on the screen. */
void bmadam_snapshot_key(void);
void bmadam_do_snapshot(void);
/* The one with the highest number, or FALSE without any. */
int bmadam_snapshot_latest(char *path, size_t size);

/* Reads one and looks whether it can be gone on from: ASK when that could do harm, as WHY
   says. Then, unless it is NO, bmadam_snapshot_restore() does it: the machine becomes the
   one it was, with its cartridge and media, which bmadam.cfg has from then on. FALSE if it
   can't after all. Either way, bmadam_snapshot_close(). */
enum snapshot_answer { SNAPSHOT_NO, SNAPSHOT_ASK, SNAPSHOT_YES };
enum snapshot_answer bmadam_snapshot_open(const char *path, char *why, size_t why_size);
int bmadam_snapshot_restore(char *why, size_t why_size);
void bmadam_snapshot_close(void);

#endif /* BMADAM_SNAPSHOTS_H_ */
