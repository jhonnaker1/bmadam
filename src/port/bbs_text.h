/*
 * bbs_text.h - a bulletin board's screens for programs of the ADAM's (bbs_text.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_BBS_TEXT_H_
#define BMADAM_BBS_TEXT_H_

#include <stdint.h>

enum {
	BBS_AS_IT_COMES,
	BBS_TEXT,                    /* plain text, a line after the other */
	BBS_ANSI                     /* the codes stay, in seven bits */
};

/* One byte becomes this many at most. */
#define BBS_TEXT_MAX 128

/* A new call, whose bytes are to become this (BBS_*). */
void bbs_text_start(int how);
/* What byte C becomes: OUT, and how many. */
unsigned bbs_text(uint8_t c, uint8_t *out);
/* Nothing more has come for now: as bbs_text(). */
unsigned bbs_text_pause(uint8_t *out);
/* What the board has asked for since the last call and wants to be sent (where the
   cursor is, which is how it finds out that there is ANSI), or NULL. */
const char *bbs_text_answer(void);

#endif /* BMADAM_BBS_TEXT_H_ */
