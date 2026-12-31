/*
 * printer_test.c - the printer's page (src/port/printer.c): what programs
 * send it, and the text that comes out. No ROMs needed. Run by run_tests.sh.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "../../src/port/printer.c"

#include <stdlib.h>
#include <zlib.h>

static double now;
static unsigned number;
static int notices;

double host_time(void) { return now; }
void osd_notify(const char *text) { (void) text; notices++; }
unsigned bmadam_next_file_number(const char *folder) { (void) folder; return ++number; }
void bmadam_media_label(char label[BMADAM_CAPTURE_LABEL_MAX]) { strcpy(label, "test"); }
void bmadam_card_path(char *path, unsigned size, const char *dir, const char *name)
{
	snprintf(path, size, "%s/%s", dir, name);
}

static int failed_tests;

static void check(int ok, const char *what)
{
	printf("%s  printer: %s\n", ok ? "PASS" : "FAIL", what);
	failed_tests += !ok;
}

static const char *contents(unsigned n)
{
	static char text[200000];
	char path[80];
	size_t size;
	FILE *f;
	snprintf(path, sizeof path, "printouts/%06u-test.txt", n);
	f = fopen(path, "rb");
	if (f == NULL)
		return "(no file)";
	size = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[size] = '\0';
	return text;
}

static void print(const char *data, int n)
{
	bmadam_printer_data(NULL, (const uint8_t *) data, n);
}
#define PRINT(s) print(s, (int) sizeof s - 1)

/* The same for the parallel printer card. */
static void print_card(const char *data, int n)
{
	bmadam_printer_card_data(NULL, (const uint8_t *) data, n);
}
#define CARD(s) print_card(s, (int) sizeof s - 1)

static void is(const char *want, const char *what)
{
	const char *got = contents(number);
	check(strcmp(got, want) == 0, what);
	if (strcmp(got, want) != 0)
		printf("--- wanted\n%s--- got\n%s---\n", want, got);
}

/* ---- Printed pictures ---- */

static uint8_t page[1 << 22];
static unsigned page_w, page_h, page_scale;

static unsigned get32(const uint8_t *p)
{
	return (unsigned) p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

/* Reads the PNG with number N, its check sums too. */
static int load_page(unsigned n)
{
	static uint8_t file[1 << 22];
	char path[80];
	uLongf size = sizeof page;
	size_t length, at = 8;
	int ok = 0;
	FILE *f;
	snprintf(path, sizeof path, "printouts/%06u-test.png", n);
	f = fopen(path, "rb");
	if (f == NULL)
		return 0;
	length = fread(file, 1, sizeof file, f);
	fclose(f);
	while (at + 12 <= length) {
		unsigned bytes = get32(file + at);
		const uint8_t *data = file + at + 8;
		if (at + 12 + bytes > length || crc32(0, data - 4, bytes + 4) != get32(data + bytes))
			return 0;
		if (memcmp(data - 4, "IHDR", 4) == 0) {
			page_w = get32(data);
			page_h = get32(data + 4);
			if (data[8] != 1 || data[9] != 3)
				return 0;
		} else if (memcmp(data - 4, "pHYs", 4) == 0)
			page_scale = get32(data);
		else if (memcmp(data - 4, "IDAT", 4) == 0)
			ok = uncompress(page, &size, data, bytes) == Z_OK
			     && size == page_h * (1 + (page_w + 7) / 8);
		at += 12 + bytes;
	}
	return ok && at == length;
}

/* Is there black at X, Y: 360ths of an inch from where the head begins? */
static int black(int x, int y)
{
	unsigned bytes = 1 + (page_w + 7) / 8;
	x += 90;
	return y >= 0 && (unsigned) y < page_h && page[y * bytes + 1 + x / 8] >> (7 - x % 8) & 1;
}

/* The black in the W by H from X, Y. */
static int ink(int x, int y, int w, int h)
{
	int i, j, n = 0;
	for (j = y; j < y + h; j++)
		for (i = x; i < x + w; i++)
			n += black(i, j);
	return n;
}

static void done(void)
{
	bmadam_printer_finish();
	if (!load_page(number)) {
		printf("no page %u\n", number);
		memset(page, 0, sizeof page);
	}
}

/* The way across that MODE makes 120 of its columns, in 360ths of an inch. */
static int across(int mode)
{
	int bytes = mode < 32 ? 1 : mode < 64 ? 3 : 6, i, x;
	uint8_t line[5 + 121 * 6] = {0x1b, '*', (uint8_t) mode, 121, 0};
	line[5] = line[5 + 120 * bytes] = 0x80;
	print_card((const char *) line, 5 + 121 * bytes);
	CARD("\r\n");
	done();
	for (i = 8, x = 0; i < 1000; i++)
		if (black(i, 1))
			x = i;
	return x - (mode < 32 ? 3 : 1);   /* the dot's own half */
}

static void test_pictures(void)
{
	static const struct { int mode, dpi; } modes[] = {
		{0, 60}, {1, 120}, {2, 120}, {3, 240}, {4, 80}, {5, 72}, {6, 90}, {7, 144},
		{32, 60}, {33, 120}, {38, 90}, {39, 180}, {40, 360}, {71, 180}, {72, 360}, {73, 360},
	};
	unsigned i, first;
	int ok, n;

	for (i = 0, ok = 1; i < sizeof modes / sizeof modes[0]; i++)
		if ((n = across(modes[i].mode)) != 120 * 360 / modes[i].dpi) {
			printf("mode %d: %d\n", modes[i].mode, n);
			ok = 0;
		}
	check(ok, "pictures: each density has its width");
	check(page_scale == 14173, "pictures: the file says 360 dots to the inch");

	/* Pins and lines: 23/216 inch as PowerPAINT, which overlaps two lines by a pin. */
	CARD("\x1b@\x1b" "3\x17\x1bK\x01\0\x81\r\n\x1bK\x01\0\x01\r\n");
	done();
	check(ink(-3, 0, 7, 6) > 30 && black(0, 38) && !black(0, 20) && black(0, 38 + 38)
	      && !black(0, 45), "pictures: pins 1/72 inch apart, lines of n/216");
	CARD("\x1b" "3\x18\x1b*\x27\x01\0\x80\0\x01\r\n\x1b*\x27\x01\0\x80\0\0\r\n");
	done();
	check(black(0, 1) && black(0, 47) && !black(0, 24) && black(0, 49) && !black(0, 60),
	      "pictures: 24 pins, 1/180 inch apart, and lines of n/180");
	CARD("\x1b@\x1b^\x01\x05\0\x80\0\0\0\0\0\0\0\0\xff\r\n");
	done();
	check(black(0, 3) && !black(0, 43) && black(12, 43) && !black(12, 3),
	      "pictures: the ninth pin");
	CARD("\x1b$\x3c\0\x1bK\x01\0\xff\x1b\\\x76\0\x1bK\x01\0\xff\x1bJ\x48\x1b\\\xfc\xff\x1bK\x01\0\xff\r\n");
	done();
	check(ink(0, 0, 350, 40) == 0 && black(360, 3) && black(360 + 360, 3)
	      && black(720 + 6 - 12, 123) && !black(700, 3), "pictures: put anywhere on the page");
	CARD("\x1b?K\x03\x1bK\x79\0\x80");
	for (i = 0; i < 119; i++)
		CARD("\0");
	CARD("\x80\r\n\x1b@");
	done();
	check(black(180, 3) && !black(600, 3), "pictures: ESC K with a density of the program's");

	/* Letters and pictures on one page. */
	CARD("I\x1bK\x02\0\xff\xff W\r\n\x0eI\r\n\x1b-1 \x1b-0\r\n");
	done();
	check(ink(0, 0, 36, 50) > 200 && ink(38, 0, 6, 40) > 180 && ink(95, 0, 36, 50) > 200
	      && ink(0, 62, 72, 45) > ink(0, 0, 34, 50) && ink(0, 120, 36, 40) == 0
	      && ink(0, 163, 36, 8) > 150, "pictures: the page's words are on it, in their sizes");

	/* Pages. */
	first = number;
	for (i = 0; i < 67; i++)
		CARD("line\r\n");
	bmadam_printer_finish();
	check(number == first + 1, "pictures: pages of only words aren't saved as pictures");
	first = number;
	CARD("\x1b" "3\x18");
	for (i = 0; i < 100; i++)
		CARD("\x1bK\x01\0\xff\r\n");
	bmadam_printer_finish();
	check(number == first + 2 && load_page(first + 1) && ink(-3, 0, 7, 3960) > 7 * 3900
	      && load_page(first + 2) && ink(-3, 0, 7, 41) > 270 && !black(0, 60),
	      "pictures: a long one goes on in the next page's file");
	/* 11 inches are 2376 of 216ths: a line that begins 12 above the fold. */
	CARD("\x1b@\x1b" "3\xc5");
	for (i = 0; i < 12; i++)
		CARD("\n");
	CARD("\x1bK\x01\0\xff\x1b" "3\x18\n\x0c");
	first = number;
	check(load_page(first - 1) && black(0, 3957) && load_page(first) && black(0, 10)
	      && !black(0, 30), "pictures: a line on the fold is half on each page");
	CARD("\x1b@\x1b" "C\0\x05\x1bK\x01\0\xff\x0c" "\x1bK\x01\0\xff\x0c");
	check(number == first + 2 && load_page(number) && page_h == 1800 && black(0, 3),
	      "pictures: pages of the length that the program says");
	bmadam_printer_finish();
	CARD("\x1b@");

	/* A picture so far is saved when the printer pauses, and grows in its file. */
	first = number;
	CARD("\x1bK\x01\0\xff\r\n");
	now += 1;
	bmadam_printer_poll();
	check(number == first, "pictures: not saved while it prints");
	now += 3;
	bmadam_printer_poll();
	ok = number == first + 1 && load_page(number) && black(0, 3) && !black(0, 63);
	CARD("\x1bK\x01\0\xff\r\n");
	now += 4;
	bmadam_printer_poll();
	check(ok && number == first + 1 && load_page(number) && black(0, 3) && black(0, 63),
	      "pictures: but when it pauses, and then it grows");
	now += 60;
	bmadam_printer_poll();
	CARD("\x1bK\x01\0\xff\r\n");
	done();
	check(number == first + 2 && black(0, 3) && !black(0, 63), "pictures: a minute later it is a new page");

	/* Anything at all: nothing breaks (this runs with the sanitizers). */
	srand(1);
	for (i = 0; i < 400000; i++) {
		static const uint8_t likely[] = "\x1b\x1b\x1b\x1b*KLYZ^3AJjC&&%xpI:$\\!WlNSDB@\0\1\2\x20\x27\x40\x48\r\n\n\t\x0c";
		uint8_t c = rand() % 3 ? likely[rand() % (sizeof likely - 1)] : (uint8_t) rand();
		/* Data of up to 64K isn't waited for. */
		if (rand() % 200 == 0)
			epson.columns = epson.skip = epson.defining = 0;
		if (c != 0x0c || rand() % 50 == 0)
			bmadam_printer_card_data(NULL, &c, 1);
	}
	bmadam_printer_finish();
	CARD("\x1b@\r");
	number += 1000;
	check(1, "pictures: 400000 bytes of nonsense");
}

/* Characters that a program draws (ESC &) and prints in place of the printer's. */
static void test_own_characters(void)
{
	/* A box of 11 by 8, on the upper pins for A and the lower ones for B. */
#define BOX "\xff\x81\x81\x81\x81\x81\x81\x81\x81\x81\xff"
	CARD("\x1b@\x1b&\0AB\x8b" BOX "\x0b" BOX "AB\x1b%\1AB\x1b%\0A\r\n");
	done();
	number--;                /* the text is the file before */
	is("ABABA\n", "own characters: in the text they are the letters");
	number++;
	CARD("\x1b%1A\r\n\x1b%0A\r\n");
	done();
	check(black(0, 3) && black(0, 38) && black(30, 3) && black(30, 38) && black(15, 3)
	      && !black(15, 20), "own characters: kept, and drawn as the program did");
	CARD("\x1b%1 B\x1bWA\r\n");
	done();
	check(!black(36, 0) && black(36, 8) && black(36, 43), "own characters: on the lower pins");
	/* From column 2 to 5 when letters have widths of their own. */
	CARD("\x1b@\x1b&\0AA\xa5\0\0\xff\0\0\xff" "12345\x1b%1\x1bp1AA\x1bp0A\r\n");
	done();
	check(black(0, 3) && black(9, 3) && black(12, 3) && black(21, 3)
	      && black(24 + 6, 3) && !black(36, 3), "own characters: proportional");
	/* Near letter quality: 12 columns of 3 bytes, 1/144 inch from pin to pin. */
	CARD("\x1b@\x1bx1\x1b&\0==\0\x0c\0");
	for (int i = 0; i < 12; i++)
		CARD("\x80\x08\0");
	CARD("\x1b%1==\r\n");
	done();
	check(black(0, 1) && black(69, 1) && black(0, 30) && !black(0, 15),
	      "own characters: near letter quality");
	/* At the place of a control code only when asked for, and never one the printer
	   knows; copying the printer's characters clears them. */
	CARD("\x1b@\x1b&\0\x01\x01\x8b" BOX "\x1b&\0\x0d\x0d\x8b" BOX "\x1b%1\x01.\x1bI1\x01\r\n"
	     "\x1b:\0\0\0\x01" "A\r\n");
	done();
	number--;
	is(".\nA\n", "own characters: at a control code's place");
	number++;
	check(!black(0, 38) && black(36, 3) && black(36, 38), "own characters: only when asked for");
	CARD("\x1b@\r\n");
	bmadam_printer_finish();
}

int main(void)
{
	int i;

	/* SmartWriter's margin when it starts. */
	PRINT("\r         ");
	bmadam_printer_poll();
	bmadam_printer_finish();
	check(number == 0, "only spaces: no file");

	/* As SmartWriter's word processor sent it: lines both ways, an empty
	   line, H2O and mc2 with their half lines. */
	PRINT("\r\x0b\x0f         The quick brown fox jumps over the lazy dog and then it goes"
	      "\x0b\x0b\x0f\b\b\b\x0e" "ereht litnu no dna no dna ,egap eht fo enil txen eht ot no"
	      "\x0b\x0b\x0f are quite a few lines of it."
	      "\x0b\x0b\x0b\x0b\x0b\x0f\b\b\b\b\b\b\b\b\b\b\b\b\x0e.hpargarap dnoceS"
	      "\x0b\x0f                        2      "
	      "\x0b\x0f\b\x0e enod  cm = E dna O H si retaW"
	      "\x0b\x0f           2");
	bmadam_printer_finish();
	is("         The quick brown fox jumps over the lazy dog and then it goes\n"
	   "         on to the next line of the page, and on and on until there\n"
	   "         are quite a few lines of it.\n"
	   "\n"
	   "         Second paragraph.\n"
	   "                                2\n"
	   "         Water is H O and E = mc  done\n"
	   "                   2\n", "SmartWriter's page, printed both ways");
	PRINT("\x0f\r");

	/* The electronic typewriter: a key at a time, the file as it goes. */
	PRINT("Hel");
	bmadam_printer_poll();
	is("Hel", "the line being typed is in the file");
	PRINT("lo");
	bmadam_printer_poll();
	is("Hello", "and grows");
	PRINT("\r\x0b\x0b" "Bye");
	now += 30;
	bmadam_printer_poll();
	is("Hello\nBye", "with the next one after it");
	now += 31;
	bmadam_printer_poll();
	is("Hello\nBye\n", "a minute without printing ends it");
	i = (int) number;
	PRINT("\r\n\n\n\nNew");
	bmadam_printer_finish();
	check((int) number == i + 1, "the next one is a new file");
	is("New\n", "which starts at its first line");

	/* CP/M's and SmartBASIC's plain text, and overstrikes. */
	PRINT("\rA\r\nB\r\n\r\nC\r____\rword\r\nword\r____\r\nx\bz\x1b\x0e.\r\n");
	bmadam_printer_finish();
	is("A\nB\n\nword\nword\nz.\n", "line feeds, underlines and escapes");
	/* One and a half and two line spacing. */
	PRINT("\ra\r\x0b\x0b\x0b" "b\r\x0b\x0b\x0b\x0b" "c\r");
	bmadam_printer_finish();
	is("a\nb\n\nc\n", "one and a half and double spacing");

	/* Past both edges, and more than the buffer between two polls. */
	PRINT("\r\b\b\b" "a\r");
	for (i = 0; i < 300; i++)
		PRINT("x");
	PRINT("\r\x0e" "ba\x0f\r\n");
	for (i = 0; i < 2000; i++)
		PRINT("0123456789 a line of text\r\n");
	bmadam_printer_finish();
	{
		const char *t = contents(number);
		check(strncmp(t, "bxx", 3) == 0 && strchr(t, '\n') == t + COLUMNS
		      && strlen(t) == COLUMNS + 1 + 2000 * 26
		      && strcmp(t + strlen(t) - 26, "0123456789 a line of text\n") == 0,
		      "a long line stops at the edge, and nothing of a long page is lost");
	}

	/* The printer card: an Epson's codes, with what follows them. */
	CARD("\x1b@\x1b" "D\x05\x0a\x14\0\x1b" "C\0\x0b\x1bM\x1b!\x08" "Bold\x1b!\0 \x1b-1line\x1b-\0\r\n"
	     "\x0e" "Wide\x14 \x0fsmall\x12\r\n\x1b" "E\xc8i\x1b" "F\ta\tb\r\n\x1b" "3\x18" "bold\rbold\r\n");
	bmadam_printer_finish();
	is("Bold line\nWide small\nHi   a    b\nbold\n", "card: an Epson's codes aren't text");
	i = notices;
	CARD("Top\r\n\x1bK\x05\0A\nB\x1b" "C\r\n\x1b*\x21\x02\0abcdef\r\n\x1b*\0\x03\0xyz\x1b^\0\x02\0wxyz"
	     "\x1bL\0\x01");
	for (int k = 0; k < 256; k++)
		CARD("P");
	CARD("Bottom\r\n");
	bmadam_printer_finish();
	number--;
	is("Top\n\n\n                      Bottom\n", "card: a picture's bytes aren't text");
	check(notices == i + 3, "card: that a picture is printed is said once, and both files' names");
	check(load_page(number + 1) && page_w == 3060 && page_h == 3960, "card: the page is a picture too");
	number++;
	for (i = 0; i < 80; i++)
		CARD("x");
	CARD("\r\n");
	for (i = 0; i < 80; i++)
		CARD(" ");
	CARD("abc\r\n\x0f");
	for (i = 0; i < 140; i++)
		CARD("y");
	CARD("\r\nend\r\n");
	bmadam_printer_finish();
	{
		const char *t = contents(number);
		check(strncmp(t + 80, "\n\nabc\ny", 7) == 0 && strcmp(t + 86 + 137, "\nyyy\nend\n") == 0,
		      "card: a line over 80, or 137 condensed, goes on in the next");
	}
	/* Both at once, in files of their own, and a sequence cut off by a reset. */
	PRINT("\rADAM");
	bmadam_printer_poll();
	i = (int) number;
	CARD("card\r\n\x1bL\xff\xff");
	bmadam_printer_poll();
	PRINT("'s\r\n");
	bmadam_printer_finish();
	is("card\n", "both printers at once: the card's");
	check((int) number == i + 1 && strcmp(contents((unsigned) i), "ADAM's\n") == 0,
	      "and the ADAM's own");
	CARD("next\r\n");
	bmadam_printer_finish();
	is("next\n", "a picture cut off by a reset doesn't swallow the next text");

	test_pictures();
	test_own_characters();

	/* A card that can't be written to. */
	remove("printouts/gone");
	i = notices;
	rename("printouts", "printouts-kept");
	fclose(fopen("printouts", "w"));
	PRINT("\rlost\r\n");
	bmadam_printer_poll();
	PRINT("lost\r\n");
	bmadam_printer_poll();
	check(notices == i + 1, "a card that can't be written to: said once");
	remove("printouts");
	bmadam_printer_finish();
	PRINT("back\r\n");
	bmadam_printer_finish();
	is("back\n", "and the next printout is saved again");
	return failed_tests != 0;
}
