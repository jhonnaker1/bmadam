/*
 * printer.c - the ADAM's printer, as text files on the card.
 *
 * The ADAM's printer is a daisy wheel: a carriage that goes both ways over
 * a page, and strikes one character at a time. Programs use all of that.
 * SmartWriter prints every other line from right to left, last letter first,
 * and moves the paper by half lines, for its line spacing and for
 * superscripts and subscripts. So what it sends isn't text yet: here each
 * character is put where the carriage is, and each line is written to the
 * file when the paper moves on.
 *
 * The control codes are the ones the ADAM Technical Reference Manual names
 * for the printer (chapter 2, the printer board), and as SmartWriter uses
 * them:
 *
 *   08  backspace: one place back, the way the carriage goes
 *   0A  line feed: a whole line
 *   0B  half a line
 *   0C  form feed (not the printer's: the next page starts on a new line)
 *   0D  carriage return: to the left edge, without moving the paper
 *   0E  shift out: print from right to left
 *   0F  shift in: from left to right again
 *   1B  escape: it and the character after it are left out
 *
 * Text can't show everything: a character printed over another replaces it,
 * and an underline is left out where there is a letter. A superscript or
 * subscript is on a line of its own.
 *
 * The files are printouts/000001-adam.txt and so on, named as the screen
 * captures are, one for each printout: until a minute without printing, a
 * reset, or the menu's Start a New Printout. One that is only spaces isn't
 * saved (SmartWriter sets its margin when it starts).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "../host.h"
#include "bmadam.h"
#include "osd.h"
#include "printer.h"
#include "screen_capture.h"

#define PRINT_FOLDER "printouts"
#define IDLE_SECONDS 60.0
#define COLUMNS 160          /* more than the carriage has */
#define MAX_BLANK_LINES 66   /* a page */

/* The line under the carriage. */
static char row[COLUMNS];
static int row_length;       /* up to its last character; 0: nothing on it */
static int column;           /* -1 to COLUMNS: past either edge */
static int leftwards;
static int half_lines;       /* since the last line written; 0: none was */
static int escape;

/* Lines finished and not in the file yet. */
static char lines[16384];
static int lines_length;

/* The printout's file: "" until there is something on the page. */
static char file_path[512];
static long file_length;     /* up to the line under the carriage */
static int unsaved, failed;
static double last_printed;

/* ---- The file ------------------------------------------------------------------ */

static void give_up(const char *path)
{
	printf("Printer: cannot write %s: %s\n", path, strerror(errno));
	if (!failed)
		osd_notify("The printout can't be saved");
	failed = TRUE;
	lines_length = 0;
	unsaved = FALSE;
}

static int new_file(void)
{
	char folder[256], label[BMADAM_CAPTURE_LABEL_MAX], text[80];
	unsigned number;
	FILE *f;
	bmadam_card_path(folder, sizeof folder, PRINT_FOLDER, "");
	folder[strlen(folder) - 1] = '\0';   /* the / at the end */
	if (mkdir(folder, 0777) != 0 && errno != EEXIST) {
		give_up(folder);
		return FALSE;
	}
	number = bmadam_next_file_number(folder);
	if (number == 0 || number > BMADAM_CAPTURE_NUMBER_MAX) {
		give_up(folder);
		return FALSE;
	}
	bmadam_media_label(label);
	snprintf(file_path, sizeof file_path, "%s/%0*u-%s.txt", folder,
	         BMADAM_CAPTURE_NUMBER_WIDTH, number, label);
	f = fopen(file_path, "wb");
	if (f == NULL) {
		give_up(file_path);
		file_path[0] = '\0';
		return FALSE;
	}
	fclose(f);
	file_length = 0;
	printf("Printer: printing to %s\n", file_path);
	snprintf(text, sizeof text, "Printing: %s", strrchr(file_path, '/') + 1);
	osd_notify(text);
	return TRUE;
}

/* Puts the finished lines in the file, and the one under the carriage as it
   is so far after them: the next time is written over it. The file is only
   open meanwhile, so the web UI can read it. */
static void save(void)
{
	FILE *f;
	int ok;
	if (!unsaved || failed)
		return;
	if (lines_length == 0 && row_length == 0)
		return;
	if (file_path[0] == '\0' && !new_file())
		return;
	f = fopen(file_path, "r+b");
	if (f == NULL) {
		give_up(file_path);
		return;
	}
	ok = fseek(f, file_length, SEEK_SET) == 0
	     && fwrite(lines, 1, (size_t) lines_length, f) == (size_t) lines_length
	     && fwrite(row, 1, (size_t) row_length, f) == (size_t) row_length;
	if (fclose(f) != 0 || !ok) {
		give_up(file_path);
		return;
	}
	file_length += lines_length;
	lines_length = 0;
	unsaved = FALSE;
}

/* ---- The page ------------------------------------------------------------------- */

static void add_line(const char *text, int n)
{
	unsaved = TRUE;
	if (lines_length + n + 1 > (int) sizeof lines)
		save();
	if (lines_length + n + 1 > (int) sizeof lines)
		return;         /* it can't be saved */
	memcpy(lines + lines_length, text, (size_t) n);
	lines_length += n;
	lines[lines_length++] = '\n';
}

/* The line under the carriage is done. Lines are two half lines apart; one
   and a half still has none between, and half a line is a superscript's. */
static void finish_row(void)
{
	int n = row_length;
	if (n == 0)
		return;
	row_length = 0;          /* before add_line(), which may save */
	add_line(row, n);
	memset(row, ' ', sizeof row);
	half_lines = 0;
}

static void feed(int halves)
{
	finish_row();
	if (half_lines < 2 * MAX_BLANK_LINES)
		half_lines += halves;
}

/* The first character on a line: the empty ones above it. None above the
   first line of a printout. */
static void start_row(void)
{
	static const char none[1];
	int blank = half_lines / 2 - 1;
	if (file_path[0] != '\0' || lines_length > 0)
		while (blank-- > 0)
			add_line(none, 0);
	half_lines = 0;
}

static void strike(char c)
{
	if (c != ' ' && column >= 0 && column < COLUMNS) {
		if (row_length == 0) {
			start_row();
			memset(row, ' ', sizeof row);
		}
		if (c != '_' || row[column] == ' ')
			row[column] = c;
		if (column >= row_length)
			row_length = column + 1;
		unsaved = TRUE;
	}
}

static void move(int by)
{
	column += by;
	if (column < -1)
		column = -1;
	if (column > COLUMNS)
		column = COLUMNS;
}

void bmadam_printer_data(void *ud, const uint8_t *data, int n)
{
	int i;
	(void) ud;
	last_printed = host_time();
	for (i = 0; i < n; i++) {
		int c = data[i] & 0x7f;
		if (escape) {
			escape = FALSE;
			continue;
		}
		switch (c) {
		case 0x08: move(leftwards ? 1 : -1); break;
		case 0x0a: feed(2); break;
		case 0x0b: feed(1); break;
		case 0x0c: feed(2); break;
		case 0x0d: column = 0; break;
		case 0x0e: leftwards = TRUE; break;
		case 0x0f: leftwards = FALSE; break;
		case 0x1b: escape = TRUE; break;
		default:
			if (c < 0x20 || c == 0x7f)
				break;
			strike((char) c);
			move(leftwards ? -1 : 1);
			break;
		}
	}
}

/* ---- Printouts ------------------------------------------------------------------- */

void bmadam_printer_finish(void)
{
	finish_row();
	save();
	if (file_path[0] != '\0')
		printf("Printer: finished %s\n", file_path);
	file_path[0] = '\0';
	file_length = 0;
	lines_length = 0;
	half_lines = 0;
	failed = FALSE;
	/* The carriage stays where it is: the program thinks it is there. */
}

void bmadam_printer_poll(void)
{
	save();
	if ((file_path[0] != '\0' || failed) && host_time() - last_printed >= IDLE_SECONDS)
		bmadam_printer_finish();
}
