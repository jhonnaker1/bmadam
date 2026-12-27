/*
 * printer_test.c - the printer's page (src/port/printer.c): what programs
 * send it, and the text that comes out. No ROMs needed. Run by run_tests.sh.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "../../src/port/printer.c"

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

static void is(const char *want, const char *what)
{
	const char *got = contents(number);
	check(strcmp(got, want) == 0, what);
	if (strcmp(got, want) != 0)
		printf("--- wanted\n%s--- got\n%s---\n", want, got);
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
