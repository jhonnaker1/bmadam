/*
 * bbs_text.c - what a bulletin board on the internet sends, for programs that knew
 * those of 1984.
 *
 * Boards draw their screens with ANSI codes (ECMA-48: ESC [ and so on) and the
 * characters 128 to 255 of the IBM PC, its code page 437. The ADAM's programs know
 * neither, and take off the eighth bit. An entry of the phone book says what to do:
 *
 *   /text  The codes are taken out, and the characters drawn with too; accented
 *          letters lose the accent. A move of the cursor is a new line or a space,
 *          and lines of nothing but drawing are left out, as every byte takes its
 *          time at a modem's speed.
 *   /ansi  For a terminal that does the codes: the 80-column unit (h19.c). They
 *          stay, and the characters to draw with are sent in seven bits, between
 *          ESC [ 12 m and ESC [ 10 m, as SCO's and Linux's consoles have it: the
 *          characters between those are the ones 128 higher.
 *
 * Either changes a file that is downloaded.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stddef.h>
#include <string.h>

#include "bbs_text.h"

#define ESC 0x1b

/* For 128 to 175 and 224 to 255. Those between are to draw with. */
static const char letters[] = "CueaaaaceeeiiiAAEaAooouuyOUcLYPfaiounNao?--//!<>";
static const char symbols[] = "aBGpSsutFOOd8fen=+><||/~'..vn2* ";
#define DRAWS(c) ((c) >= 176 && (c) < 224)

static struct {
	int how;
	int state;                   /* 0, ESC, '[' in a code, or '(' before its last */
	uint8_t code[40];            /* the code so far */
	unsigned length;
	int high;                    /* ANSI: ESC [ 12 m was sent */
	int far;                     /* ... the cursor was sent to the far corner */
	const char *answer;
	/* Text: of this line */
	int shown;                   /* something was sent */
	int left_out;                /* something wasn't, since the last that was */
	int spaces;                  /* not sent yet */
	int after_space;             /* the last sent was one */
	int after_return;
	int blank;                   /* the line before was empty */
} t;

static uint8_t *to;

static void put(uint8_t c)
{
	*to++ = c;
}

static void put_string(const char *s)
{
	while (*s != '\0')
		put((uint8_t) *s++);
}

void bbs_text_start(int how)
{
	memset(&t, 0, sizeof t);
	t.how = how;
	t.blank = 1;
}

const char *bbs_text_answer(void)
{
	const char *answer = t.answer;
	t.answer = NULL;
	return answer;
}

/* The first number of a code, or 0. */
static int number(void)
{
	unsigned i;
	int v = 0;
	for (i = 0; i < t.length && t.code[i] >= '0' && t.code[i] <= '9' && v < 1000; i++)
		v = v * 10 + t.code[i] - '0';
	return v;
}

/* ---- Text ---- */

/* WANTED: the board sent a new line, not a move of the cursor. */
static void end_line(int wanted)
{
	if (t.shown || (wanted && !t.left_out && !t.blank)) {
		put_string("\r\n");
		t.blank = !t.shown;
	}
	t.shown = t.left_out = t.spaces = t.after_space = 0;
}

static void text(uint8_t c)
{
	if (t.left_out)
		t.spaces = t.shown && !t.after_space;
	for (; t.spaces > 0; t.spaces--)
		put(' ');
	put(c);
	t.shown = 1;
	t.left_out = t.after_space = 0;
}

static void text_code(uint8_t last)
{
	switch (last) {
	case 'C': case 'G':
		t.left_out = 1;
		break;
	case 'A': case 'B': case 'E': case 'F': case 'H': case 'J': case 'd': case 'f':
		end_line(0);
		break;
	default:
		break;
	}
}

static void text_byte(uint8_t c)
{
	if (t.after_return && c != 0 && c != '\r') {
		t.after_return = 0;
		if (c == '\n') {
			end_line(1);
			return;
		}
		if (t.shown)
			put('\r');
		t.spaces = t.left_out = 0;
	}
	switch (c) {
	case '\r': t.after_return = 1; break;
	case '\n': end_line(1); break;
	case '\f': end_line(0); break;
	case '\a': put(c); break;
	case '\t': t.left_out = 1; break;
	case '\b':
		if (t.spaces > 0)
			t.spaces--;
		else if (t.shown)
			put(c);
		break;
	case ' ':
		if (t.shown && !t.left_out) {
			put(c);
			t.after_space = 1;
		} else if (t.spaces < 79)
			t.spaces++;
		break;
	default:
		if (DRAWS(c))
			t.left_out = 1;
		else if (c > ' ' && c != 0x7f)
			text(c);
		break;
	}
}

/* ---- ANSI ---- */

static void ansi_code(uint8_t last)
{
	unsigned i;
	if (last == 'n' && number() == 6) {
		t.answer = t.far ? "\033[24;80R" : "\033[1;1R";
		return;
	}
	if (last == 'H' || last == 'f')
		t.far = number() >= 24;
	put(ESC);
	put('[');
	for (i = 0; i < t.length; i++)
		put(t.code[i]);
	put(last);
}

static void ansi_byte(uint8_t c)
{
	int high = DRAWS(c);
	/* The others are the same either way (h19.c). */
	if (high != t.high && (high || (c >= 0x30 && c < 0x60)))
		put_string(high ? "\033[12m" : "\033[10m");
	else
		high = t.high;
	t.high = high;
	put(c & 0x7f);
}

unsigned bbs_text_pause(uint8_t *out)
{
	to = out;
	if (t.high && t.state == 0) {
		put_string("\033[10m");
		t.high = 0;
	}
	return (unsigned) (to - out);
}

/* ---- */

unsigned bbs_text(uint8_t c, uint8_t *out)
{
	to = out;
	if (t.how == BBS_AS_IT_COMES) {
		put(c);
		return 1;
	}
	/* Dots, a check mark, a small 2 and a block: these are drawn with too. */
	if (t.how == BBS_TEXT && c >= 249)
		c = 219;
	if (c >= 128 && !DRAWS(c))
		c = (uint8_t) (c < 176 ? letters[c - 128] : symbols[c - 224]);
	if (c == ESC) {
		t.state = ESC;
	} else if (t.state == ESC) {
		t.state = c == '[' || c == '(' ? c : c == ')' ? '(' : 0;
		t.length = 0;
		if (t.how == BBS_ANSI && c != '[') {
			put(ESC);
			put(c & 0x7f);
		}
	} else if (t.state == '(') {
		t.state = 0;
		if (t.how == BBS_ANSI)
			put(c & 0x7f);
	} else if (t.state == '[' && c >= 0x20 && c < 0x7f) {
		if (c < 0x40) {
			if (t.length < sizeof t.code)
				t.code[t.length++] = c;
		} else {
			t.state = 0;
			if (t.how == BBS_ANSI)
				ansi_code(c);
			else
				text_code(c);
		}
	} else {
		t.state = 0;
		if (t.how == BBS_ANSI)
			ansi_byte(c);
		else
			text_byte(c);
	}
	return (unsigned) (to - out);
}
