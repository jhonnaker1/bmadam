/*
 * keymap.c - the PC's keyboard as the ADAM's, for BMAdam.
 *
 * The ADAM's keyboard is a device on AdamNet that sends a code for each
 * key pressed (adamcore keeps them for EOS to read): ASCII for the letters,
 * digits and signs, and Coleco's own codes for the ADAM's other keys. The
 * codes are from the ADAM Technical Reference Manual's keyboard table
 * (Appendix 1, "ASCII keycode table for the ADAM keyboard", rev. 9, 1983):
 *
 *   HOME 80, Smart Keys I-VI 81-86 (with Shift 89-8E), WILD CARD 90,
 *   UNDO 91, MOVE/COPY 92, STORE/GET 93, INSERT 94, PRINT 95, CLEAR 96,
 *   DELETE 97 (each with Shift 8 more), the arrows A0-A3 (up, right, down,
 *   left), with Control A4-A7, two at once A8-AB (up and right, right and
 *   down, down and left, left and up), HOME and an arrow AC-AF, Shift
 *   BACKSPACE B8, Shift TAB B9, ESCAPE/WP 1B, Control and a letter 01-1A,
 *   Control and 2 00, [ 1B, \ 1C, ] 1D, ^ 1E, 6 1F, DELETE 7F (^ has a key
 *   of its own there; here it is Shift 6).
 *
 * The PC's keys: the letters, digits and signs as on a US keyboard; F1 to
 * F6 the Smart Keys; F7 WILD CARD, F8 UNDO, F9 MOVE/COPY, F10 STORE/GET;
 * Home HOME, Insert INSERT, Delete DELETE, End CLEAR, Page Down PRINT,
 * Escape ESCAPE/WP. Caps Lock is the ADAM's LOCK, for the letters.
 *
 * The keys the table marks as repeating repeat while held, after half a
 * second, 15 times a second.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <string.h>

#include "../host.h"
#include "adam_machine.h"
#include "bmadam.h"

#define REPEAT_DELAY 0.5
#define REPEAT_RATE  (1.0 / 15.0)

static int lock;                  /* the LOCK key */
static int held_usage;            /* the key repeating, 0 for none */
static uint8_t held_code;
static double next_repeat;
static int repeats_sent;
static int arrows;                /* arrows held: 1 up, 2 right, 4 down, 8 left */

/* The US keyboard's digits and signs, without and with Shift, from the
   usage of '1' (0x1e) to '/' (0x38). */
static const char plain[] = "1234567890\r\x1b\x08\t -=[]\\#;'`,./";
static const char shifted[] = "!@#$%^&*()\r\x1b\x08\t _+{}|~:\"~<>?";

static int shift_held(void)
{
	return (host_key_modifiers() & 0x22) != 0;
}

static int ctrl_held(void)
{
	return (host_key_modifiers() & 0x11) != 0;
}

static int arrow_code(void)
{
	static const uint8_t diagonal[16] = {
		0, 0, 0, 0xa8, 0, 0, 0xa9, 0, 0, 0xab, 0, 0, 0xaa, 0, 0, 0
	};
	static const uint8_t single[16] = {
		0, 0xa0, 0xa1, 0, 0xa2, 0, 0, 0, 0xa3, 0, 0, 0, 0, 0, 0, 0
	};
	int base;
	if (diagonal[arrows & 15])
		return diagonal[arrows & 15];
	base = single[arrows & 15];
	if (base == 0)
		return 0;
	if (host_key_down(USAGE_HOME))
		return base + 0x0c;          /* HOME and an arrow: AC-AF */
	if (ctrl_held())
		return base + 4;             /* Control and an arrow: A4-A7 */
	return base;
}

#define NO_CODE (-1)

/* The ADAM's code for a key pressed, and whether it repeats; NO_CODE for
   none (0 is Control 2's). */
static int code_for(int usage, int *repeats)
{
	int shift = shift_held(), ctrl = ctrl_held();
	*repeats = TRUE;
	if (usage >= USAGE_A && usage <= USAGE_Z) {
		int letter = usage - USAGE_A;
		if (ctrl) {
			*repeats = FALSE;
			return 1 + letter;
		}
		return ((shift != 0) != (lock != 0) ? 'A' : 'a') + letter;
	}
	if (usage >= USAGE_1 && usage <= 0x38) {
		int k = usage - USAGE_1;
		switch (usage) {
		case USAGE_RETURN:
			*repeats = FALSE;
			return 0x0d;
		case USAGE_ESCAPE:
			*repeats = FALSE;
			return 0x1b;
		case USAGE_BACKSPACE:
			return shift ? 0xb8 : 0x08;
		case USAGE_TAB:
			*repeats = FALSE;
			return shift ? 0xb9 : 0x09;
		}
		if (ctrl) {
			int code = NO_CODE;
			switch (usage) {
			case 0x1f: code = 0x00; break;                /* 2 */
			case 0x23: code = shift ? 0x1e : 0x1f; break; /* ^, 6 */
			case 0x2f: code = 0x1b; break;                /* [ */
			case 0x30: code = 0x1d; break;                /* ] */
			case 0x31:
			case 0x32: code = 0x1c; break;                /* backslash */
			}
			if (code != NO_CODE) {
				*repeats = FALSE;
				return code;
			}
		}
		return (uint8_t) (shift ? shifted[k] : plain[k]);
	}
	if (usage >= USAGE_F1 && usage <= USAGE_F6) {
		*repeats = FALSE;
		return (shift ? 0x89 : 0x81) + (usage - USAGE_F1);
	}
	*repeats = FALSE;
	switch (usage) {
	case USAGE_F7: return shift ? 0x98 : 0x90;          /* WILD CARD */
	case USAGE_F8: return shift ? 0x99 : 0x91;          /* UNDO */
	case USAGE_F9: return shift ? 0x9a : 0x92;          /* MOVE/COPY */
	case USAGE_F10: return shift ? 0x9b : 0x93;         /* STORE/GET */
	case USAGE_INSERT: return shift ? 0x9c : 0x94;
	case USAGE_PAGEDOWN: return shift ? 0x9d : 0x95;    /* PRINT */
	case USAGE_END: return shift ? 0x9e : 0x96;         /* CLEAR */
	case USAGE_DELETE:
		if (ctrl)
			return 0x7f;
		return shift ? 0x9f : 0x97;
	case USAGE_HOME: return 0x80;
	case USAGE_KP_ENTER: return 0x0d;
	}
	return NO_CODE;
}

static int arrow_bit(int usage)
{
	switch (usage) {
	case USAGE_UP: return 1;
	case USAGE_RIGHT: return 2;
	case USAGE_DOWN: return 4;
	case USAGE_LEFT: return 8;
	}
	return 0;
}

static void send(int usage, int code, int repeats)
{
	adam_key((uint8_t) code);
	if (repeats) {
		held_usage = usage;
		held_code = (uint8_t) code;
		next_repeat = host_time() + REPEAT_DELAY;
	} else {
		held_usage = 0;
	}
}

void bmadam_key(int usage, int pressed)
{
	int code, repeats, bit = arrow_bit(usage);
	if (bit) {
		if (pressed)
			arrows |= bit;
		else
			arrows &= ~bit;
		code = arrow_code();
		if (pressed && code != 0)
			send(usage, code, code < 0xac);
		else if (!pressed && held_usage == usage)
			held_usage = 0;
		return;
	}
	if (!pressed) {
		if (usage == held_usage)
			held_usage = 0;
		return;
	}
	if (usage == USAGE_CAPS_LOCK) {
		lock = !lock;
		return;
	}
	code = code_for(usage, &repeats);
	if (code != NO_CODE)
		send(usage, code, repeats);
}

void bmadam_key_repeat(void)
{
	double now;
	if (held_usage == 0)
		return;
	now = host_time();
	if (now < next_repeat)
		return;
	if (arrow_bit(held_usage))
		held_code = (uint8_t) arrow_code();
	if (held_code != 0)
		adam_key(held_code);
	repeats_sent++;
	next_repeat = now + REPEAT_RATE;
}

int bmadam_key_repeats(void)
{
	return repeats_sent;
}

void bmadam_release_keys(void)
{
	held_usage = 0;
	arrows = 0;
}
