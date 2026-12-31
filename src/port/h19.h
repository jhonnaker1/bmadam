/*
 * h19.h - the terminal in the ADAM's 80-column units: a Heath H19 (h19.c).
 * No other part of BMAdam is needed for it, but for snapshot_io.h.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_H19_H_
#define BMADAM_H19_H_

#include <stdint.h>

#include "snapshot_io.h"

#define H19_COLS 80
#define H19_ROWS 25                     /* the last one is off at first */
#define H19_W (H19_COLS * 8)
#define H19_H (H19_ROWS * 20)           /* each of its lines is drawn twice */

/* Switched on. Eve's unit has a blinking block for a cursor, and ESC f and
   ESC g, which switch its monitor between it and the ADAM. */
void h19_power(int eve);
/* Its state, for a snapshot (snapshots.c). */
void h19_state(struct snapshot_io *io);
/* A byte from the ADAM. */
void h19_receive(uint8_t c);
/* The next byte of the terminal's answers (ESC n, ESC Z), or -1. */
int h19_answer(void);

/* What it asked for since the last call: the monitor to itself or for the
   ADAM (Eve's), or its bell. */
#define H19_SHOW_SELF 1
#define H19_SHOW_ADAM 2
#define H19_BELL      4
int h19_events(void);

/* Draws what has changed since the last call, or everything (ALL), H19_W by
   H19_H pixels. FRAME counts frames, for the cursor. TRUE if anything was. */
int h19_draw(uint16_t *pixels, int pitch, uint16_t ink, uint16_t paper, int all,
             unsigned frame);
/* Line Y (0 to H19_H) as it was last drawn, two pixels to a byte (the left in
   the high half), 1 for ink and 0 for paper: H19_W / 2 bytes. */
void h19_line(int y, uint8_t *line);
/* The screen as text, a line each row, for the PC simulator's tests: graphics
   characters are the letters they are sent as. */
void h19_text(char *out, unsigned size);

#endif /* BMADAM_H19_H_ */
