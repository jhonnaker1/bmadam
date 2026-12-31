/*
 * f18a.h - an F18A in the TMS9928A's place (f18a.c), for machine.c and screen.c.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_F18A_H_
#define BMADAM_F18A_H_

#include <stdint.h>

#include "snapshot_io.h"

struct adamcore;

/* The picture with its border: a pixel of the TMS9928A's is two wide, and there are
   240 or 480 lines. */
#define F18A_W 568
#define F18A_H_MAX 480

/* Puts one, just switched on, in the machine CORE. Returns 0, or -1. */
int f18a_connect(struct adamcore *core);

/* The last whole frame, RGB565, F18A_W by *LINES. */
const uint16_t *f18a_picture(int *lines);
/* The colours it is drawn in: adamcore's palettes, of which 0 and 2 leave the F18A's
   own alone. */
void f18a_set_palette(int palette);

/* The chip's state, for a snapshot (snapshots.c). */
void f18a_state(struct snapshot_io *io);

/* The text on the screen, for the PC simulator's tests. */
void f18a_text(char *out, unsigned size);

#endif /* BMADAM_F18A_H_ */
