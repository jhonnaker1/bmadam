/*
 * h19_test.c - the 80-column units' terminal (src/port/h19.c): what the ADAM
 * sends it, and the screen and answers that come of it. No ROMs needed. Run by
 * run_tests.sh.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>

#include "../../src/port/h19.c"

static int failed_tests;

static void check(int ok, const char *what)
{
	printf("%s  h19: %s\n", ok ? "PASS" : "FAIL", what);
	failed_tests += !ok;
}

static void bytes(const char *s, int n)
{
	while (n-- > 0)
		h19_receive((uint8_t) *s++);
}
#define SEND(s) bytes(s, (int) sizeof(s) - 1)

/* Switched on, with a letter in the first column of lines 1 to 24 (A to X). */
static void letters(void)
{
	int r;
	h19_power(0);
	for (r = 0; r < 24; r++) {
		char s[4] = {0x1b, 'Y', (char) (0x20 + r), ' '};
		bytes(s, 4);
		h19_receive((uint8_t) ('A' + r));
	}
}

/* The first column, lines 1 to 25. */
static int first_column(const char *want)
{
	static char text[4000];
	char *p = text;
	int r;
	h19_text(text, sizeof text);
	for (r = 0; r < 25; r++) {
		char c = *p == '\n' ? ' ' : *p;
		if (c != want[r])
			return 0;
		p = strchr(p, '\n') + 1;
	}
	return 1;
}

/* Whether line R (0 to 24) has this text, without the spaces at its end. */
static int line_is(int r, const char *want)
{
	static char text[4000];
	char *p = text;
	h19_text(text, sizeof text);
	while (r-- > 0)
		p = strchr(p, '\n') + 1;
	*strchr(p, '\n') = '\0';
	return strcmp(p, want) == 0;
}

/* Where the cursor is, as ESC n answers. */
static int cursor_is(int r, int c)
{
	SEND("\033n");
	return h19_answer() == 0x1b && h19_answer() == 'Y' && h19_answer() == r + 0x20
	       && h19_answer() == c + 0x20 && h19_answer() == -1;
}

int main(void)
{
	static uint16_t pixels[H19_W * H19_H];
	static uint8_t packed[H19_W / 2];
	int i, x, y, ok;

	h19_power(0);
	SEND("Hello\r\nADAM\b\bX");
	check(line_is(0, "Hello") && line_is(1, "ADXM") && cursor_is(1, 3), "text, CR, LF, backspace");
	SEND("\rA\tB\tC");
	check(line_is(1, "ADXM    B       C") && cursor_is(1, 17), "tabs, every eight columns");
	SEND("\033Y m\t\t\tT");
	check(cursor_is(0, 79), "and each of the last eight");
	h19_power(0);
	h19_receive('A' | 0x80);
	h19_receive(0x7f);
	h19_receive(0);
	check(line_is(0, "A"), "seven bits, and nothing for DEL and NUL");

	letters();
	check(first_column("ABCDEFGHIJKLMNOPQRSTUVWX "), "ESC Y");
	SEND("\033Y7 \n");
	check(first_column("BCDEFGHIJKLMNOPQRSTUVWX  ") && cursor_is(23, 0), "a line feed on line 24 scrolls");
	letters();
	SEND("\033H\033I");
	check(first_column(" ABCDEFGHIJKLMNOPQRSTUVW ") && cursor_is(0, 0), "ESC I on line 1 scrolls back");
	letters();
	SEND("\033Y\"%\033L");
	check(first_column("AB CDEFGHIJKLMNOPQRSTUVW ") && cursor_is(2, 0), "ESC L puts a line in");
	letters();
	SEND("\033Y\"%\033M");
	check(first_column("ABDEFGHIJKLMNOPQRSTUVWX  ") && cursor_is(2, 0), "ESC M takes one out");
	letters();
	SEND("\033Y\"%\033J");
	check(first_column("ABC                      ") && cursor_is(2, 5), "ESC J erases to the end");
	letters();
	SEND("\033Y\"%\033b");
	check(first_column("   DEFGHIJKLMNOPQRSTUVWX ") && cursor_is(2, 5), "ESC b erases from the start");

	letters();
	SEND("\033Y8 no\033x1\033Y8 yes\033j\033H");
	check(line_is(24, "yes"), "line 25, once ESC x 1 has it on");
	SEND("\033Y7 \n\n\033E");
	check(first_column("                        y"), "it neither scrolls nor goes with ESC E");
	SEND("\033k\n\033A\033B\033I");
	check(cursor_is(24, 3), "nothing but ESC Y and ESC H leaves it");
	SEND("\033y1");
	check(line_is(24, "") && cursor_is(0, 0), "ESC y 1 turns it off");

	h19_power(0);
	SEND("abcdef\033Y \"\033NX\033@12\033O3");
	check(line_is(0, "abX123f") || line_is(0, "abX123ef"), "ESC N, ESC @ and ESC O");
	SEND("\033Y \"\033o");
	check(line_is(0, "   123f") || line_is(0, "   123ef"), "ESC o");
	SEND("\033K\033Y !z\033l");
	check(line_is(0, ""), "ESC K and ESC l");
	SEND("\033Y(\177ok");
	check(line_is(8, "                                                                               o")
	      && line_is(9, "k"), "a column too far is the last; then the next line");
	SEND("\033Y`!x");
	check(line_is(9, "kx"), "a line that isn't there changes only the column");
	h19_power(0);
	for (i = 0; i < 80; i++)
		h19_receive('=');
	check(cursor_is(0, 79), "a full line leaves the cursor on it");
	SEND("\r\n");
	check(cursor_is(1, 0), "so CR LF doesn't skip one");
	SEND("\033w\033Y noxyz");
	check(cursor_is(0, 79) && line_is(1, ""), "ESC w: no next line");
	h19_power(0);
	SEND("\033A\033D\033Y7o\033B\033C");
	check(cursor_is(23, 79), "the cursor stays on the screen");
	SEND("\033H\033x9\n\033x8\r");
	check(cursor_is(2, 0), "ESC x 8 and ESC x 9");

	SEND("\033Z");
	check(h19_answer() == 0x1b && h19_answer() == '/' && h19_answer() == 'K'
	      && h19_answer() == -1, "ESC Z says it is an H19 (VT52)");
	h19_power(0);
	SEND("\033rA\033t\033[\033<ok");
	check(line_is(0, "ok"), "ESC r and those it doesn't have show nothing");

	/* ESC [, as bulletin boards send it. */
	letters();
	SEND("\033[3;5HX\033[2AY\033[10CZ\033[4D-");
	check(line_is(2, "C   X") && line_is(0, "A    Y       -  Z"), "ESC [: the cursor's moves");
	SEND("\033[99;99H");
	check(cursor_is(23, 79), "ESC [ H stays on the screen");
	SEND("\033[3;2H\033[K\033[5;1H\033[1K\033[7;1H\033[2K\033[9;1H\033[J");
	check(first_column("ABCD F H                 ") && line_is(2, "C"), "ESC [ J and ESC [ K");
	letters();
	SEND("\033[2;3H\033[2M\033[L");
	check(first_column("A DEFGHIJKLMNOPQRSTUVWX  ") && cursor_is(1, 2), "ESC [ L and ESC [ M");
	SEND("\033[1;1Habcdef\033[1;2H\033[2P\033[3@\033[7GX\033[1X");
	check(line_is(0, "a   deX"), "ESC [ P, ESC [ @ and ESC [ X");
	SEND("\033[5;6H\033[s\033[2J");
	check(first_column("                         ") && cursor_is(0, 0), "ESC [ 2 J");
	SEND("\033[u\033[6n");
	check(h19_answer() == 0x1b && h19_answer() == '[' && h19_answer() == '5' && h19_answer() == ';'
	      && h19_answer() == '6' && h19_answer() == 'R' && h19_answer() == -1,
	      "ESC [ s and u, and ESC [ 6 n");
	h19_power(0);
	SEND("\033[7ma\033[0mb\033[30;47mc\033[37;44md\033[1;33;40me");
	check((cells[0][0] & REVERSE) && !(cells[0][1] & REVERSE) && (cells[0][2] & REVERSE)
	      && !(cells[0][3] & REVERSE) && !(cells[0][4] & REVERSE) && line_is(0, "abcde"),
	      "ESC [ m: reverse, and dark on light");
	h19_power(0);
	SEND("\033[12mD[ \\_01\033[7m[\033[0;10mD");
	check(cells[0][0] == GRAPHICS + 'a' - 0x5e && cells[0][1] == (BLANK | REVERSE)
	      && cells[0][2] == BLANK && cells[0][3] == ((GRAPHICS + 'p' - 0x5e) | REVERSE)
	      && cells[0][4] == GRAPHICS + 'p' - 0x5e && cells[0][5] == SHADE
	      && cells[0][6] == GRAPHICS + 'i' - 0x5e && cells[0][7] == BLANK
	      && cells[0][8] == 'D' - 0x20, "ESC [ 12 m: a PC's characters");
	h19_power(0);
	SEND("\033<a\033Eb\0337\033Dc\0338d\033[?2h\033Hx");
	check(line_is(0, "x") && line_is(1, "bd") && line_is(2, " c"), "ESC <, and ESC [ ? 2 h back");

	h19_power(0);
	SEND("\033f\033g");
	check(h19_events() == 0, "ESC f and ESC g are Eve's");
	h19_power(1);
	SEND("\007\033f");
	check(h19_events() == (H19_BELL | H19_SHOW_SELF) && h19_events() == 0, "the bell, and ESC f");
	SEND("\033g");
	check(h19_events() == H19_SHOW_ADAM, "ESC g");

	/* The picture: a T, in reverse, and then the line's graphics. */
	h19_power(0);
	SEND("\033x5T\033pT\033q\033Fa");
	h19_draw(pixels, H19_W, 1, 0, 1, 0);
	for (ok = 1, y = 0; y < 20; y++)
		for (x = 0; x < 8; x++)
			ok &= pixels[y * H19_W + x] != pixels[y * H19_W + 8 + x]
			      && pixels[y * H19_W + x] == pixels[(y ^ 1) * H19_W + x];
	check(ok, "ESC p shows characters in reverse");
	for (ok = 1, x = 16; x < 24; x++)
		ok &= pixels[8 * H19_W + x] == 1 && pixels[2 * H19_W + x] == 0;
	check(ok, "ESC F: a line for an a");
	for (ok = 1, y = 0; y < H19_H; y++) {
		h19_line(y, packed);
		for (x = 0; x < H19_W; x++)
			ok &= (packed[x / 2] >> (x & 1 ? 0 : 4) & 15) == pixels[y * H19_W + x];
	}
	check(ok, "a capture's lines are the picture's");
	check(!h19_draw(pixels, H19_W, 1, 0, 0, BLINK_FRAMES), "nothing to draw when nothing changed");
	SEND("\033y5");
	check(h19_draw(pixels, H19_W, 1, 0, 0, 0) && pixels[18 * H19_W + 24] == 1
	      && h19_draw(pixels, H19_W, 1, 0, 0, BLINK_FRAMES) && pixels[18 * H19_W + 24] == 0,
	      "the cursor, blinking");

	/* Anything at all: the sanitizers watch. */
	{
		unsigned seed = 1;
		h19_power(1);
		for (i = 0; i < 3000000; i++) {
			seed = seed * 1103515245 + 12345;
			h19_receive((uint8_t) ((seed >> 16) % 4 == 0 ? 0x1b : seed >> 18));
			if (row < 0 || row > LAST || col < 0 || col >= H19_COLS || (row == LAST && !line25))
				break;
			if (i % 5000 == 0)
				h19_draw(pixels, H19_W, 1, 0, 0, (unsigned) i);
			h19_answer();
		}
		check(i == 3000000, "three million random bytes keep the cursor on the screen");
	}
	return failed_tests != 0;
}
