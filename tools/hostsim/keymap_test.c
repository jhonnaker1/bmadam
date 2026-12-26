/*
 * keymap_test.c - the codes the PC's keys send as the ADAM's
 * (src/port/keymap.c), against the keyboard table in Coleco's ADAM Technical
 * Reference Manual. No ROMs needed. Run by run_tests.sh.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>

#include "../../src/port/keymap.c"

#define CTRL  0x01
#define SHIFT 0x02

static unsigned modifiers;
static int sent = -1, sends, failed;
static double now;

double host_time(void) { return now; }
int host_key_down(int usage) { (void) usage; return 0; }
unsigned host_key_modifiers(void) { return modifiers; }
void adam_key(uint8_t code) { sent = code; sends++; }

static void key(const char *name, unsigned mods, int usage, int code, int repeats)
{
	int ok;
	modifiers = mods;
	sent = -1;
	sends = 0;
	bmadam_key(usage, 1);
	now += 1.0;
	bmadam_key_repeat();
	bmadam_key(usage, 0);
	ok = sent == code && sends == (code < 0 ? 0 : repeats ? 2 : 1);
	printf("%s  keymap: %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok)
		printf("      sent %d (%d times), not %d\n", sent, sends, code);
	failed += !ok;
}

int main(void)
{
	key("Control 2 is 00", CTRL, 0x1f, 0x00, 0);
	key("Control A is 01", CTRL, USAGE_A, 0x01, 0);
	key("Control [ is 1B", CTRL, 0x2f, 0x1b, 0);
	key("Control \\ is 1C", CTRL, 0x31, 0x1c, 0);
	key("Control ] is 1D", CTRL, 0x30, 0x1d, 0);
	key("Control ^ is 1E", CTRL | SHIFT, 0x23, 0x1e, 0);
	key("Control 6 is 1F", CTRL, 0x23, 0x1f, 0);
	key("Control DELETE is 7F", CTRL, USAGE_DELETE, 0x7f, 0);
	key("DELETE is 97", 0, USAGE_DELETE, 0x97, 0);
	key("Shift DELETE is 9F", SHIFT, USAGE_DELETE, 0x9f, 0);
	key("2 is 32, and repeats", 0, 0x1f, '2', 1);
	key("Shift 6 is ^, and repeats", SHIFT, 0x23, '^', 1);
	key("] is 5D, and repeats", 0, 0x30, ']', 1);
	key("F11 sends nothing", 0, USAGE_F11, -1, 0);
	return failed != 0;
}
