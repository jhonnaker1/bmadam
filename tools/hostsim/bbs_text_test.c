/*
 * bbs_text_test.c - what a bulletin board's screens become for the ADAM's programs
 * (src/port/bbs_text.c). Run by run_tests.sh.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/port/bbs_text.h"

static int failed_tests;

static void check(int ok, const char *what)
{
	printf("%s  bbs_text: %s\n", ok ? "PASS" : "FAIL", what);
	failed_tests += !ok;
}

/* Whether S becomes WANT. */
static int becomes(int how, const char *s, const char *want)
{
	uint8_t out[4000];
	unsigned n = 0;
	bbs_text_start(how);
	while (*s != '\0')
		n += bbs_text((uint8_t) *s++, out + n);
	n += bbs_text_pause(out + n);
	return n == strlen(want) && memcmp(out, want, n) == 0;
}

int main(void)
{
	const char *answer;
	unsigned i, most = 0;

	check(becomes(BBS_AS_IT_COMES, "\033[1m\xdb\r\n\x82", "\033[1m\xdb\r\n\x82"), "as it comes");

	check(becomes(BBS_TEXT, "\033[0;1;33mHello\033[0m, world\r\n>", "Hello, world\r\n>"),
	      "text: colours are taken out");
	check(becomes(BBS_TEXT, "\033[2J\033[HOne\033[5;10HTwo\033[20CThree", "One\r\nTwo Three"),
	      "text: moves are a new line or a space");
	check(becomes(BBS_TEXT, "A\r\n\xdb\xdb  \xdb\r\n \xb0\r\nB\r\n\r\n\r\nC", "A\r\nB\r\n\r\nC"),
	      "text: no lines of drawing, and one empty line at a time");
	check(becomes(BBS_TEXT, "\xb3 Caf\x82 \xb3 5\xf8 \xb3\r\n", "Cafe 5' \r\n"),
	      "text: letters lose accents, frames go");
	check(becomes(BBS_TEXT, "  a  b \b \b", "  a  b \b \b"), "text: spaces and backspaces stay");
	check(becomes(BBS_TEXT, "10%\r20%\r\n", "10%\r20%\r\n"), "text: a Return alone too");
	check(becomes(BBS_TEXT, "\033(Ux\033[?7h\x05\x7fy", "xy"), "text: other codes show nothing");

	check(becomes(BBS_ANSI, "\033[1;31mA\xdb \033[5C\xb0" "0\xc4", "\033[1;31mA\033[12m[ \033[5C0"
	              "\033[10m0\033[12mD\033[10m"), "ANSI: seven bits, and few changes of set");
	check(becomes(BBS_ANSI, "\033(B\x81\xff!", "\033(Bu !"), "ANSI: the other characters");
	check(becomes(BBS_ANSI, "\033[24;80H\033[6n", "\033[24;80H") && (answer = bbs_text_answer()) != NULL
	      && strcmp(answer, "\033[24;80R") == 0 && bbs_text_answer() == NULL,
	      "ANSI: a board that asks is told how large the screen is");
	check(becomes(BBS_ANSI, "\033[6n", "") && (answer = bbs_text_answer()) != NULL
	      && strcmp(answer, "\033[1;1R") == 0, "or where the cursor is");
	check(becomes(BBS_TEXT, "\033[6n", "") && bbs_text_answer() == NULL, "but not for text");

	srand(1);
	for (i = 0; i < 3000000; i++) {
		uint8_t out[1000];
		unsigned n;
		if (i % 1000 == 0)
			bbs_text_start(i % 2000 ? BBS_TEXT : BBS_ANSI);
		n = bbs_text((uint8_t) (rand() % 4 == 0 ? "\033[ "[rand() % 3] : rand() >> 8), out);
		if (n > most)
			most = n;
	}
	check(most <= BBS_TEXT_MAX, "three million random bytes are never more than there is room for");
	return failed_tests != 0;
}
