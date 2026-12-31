/*
 * printer.c - the ADAM's printers, as text files on the card: its own, and one on
 * a parallel printer card.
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
 * The other printer is whatever people connected to such a card: mostly an Epson
 * or one with its codes (ESC/P), which are nothing like the ADAM's. It prints
 * only from left to right, and its escape sequences have any number of bytes after
 * them, up to a whole line of a picture. Here they are followed to their end, so that
 * none of them is taken for text: the file has only the words. A page with a picture
 * is also saved as a picture of the page (paper.c), so everything that goes on it is
 * drawn there too, dot by dot: the letters in their sizes, and the pictures, by
 * Epson's ESC/P Reference Manual. Each printer has a page of its own, and both can
 * print at once.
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
#include "font_h19.h"
#include "osd.h"
#include "paper.h"
#include "printer.h"
#include "screen_capture.h"

#define PRINT_FOLDER "printouts"
#define IDLE_SECONDS 60.0
#define PICTURE_SECONDS 3.0  /* a picture is saved when the printer pauses */
#define COLUMNS 160          /* more than a carriage has */
#define MAX_BLANK_LINES 66   /* a page */

struct page {
	int epson;                   /* on the printer card, with ESC/P's codes */

	/* The line under the carriage. */
	char row[COLUMNS];
	int row_length;              /* up to its last character; 0: nothing on it */
	int column;                  /* -1 to COLUMNS: past either edge */
	int leftwards;
	int half_lines;              /* since the last line written; 0: none was */

	int escape;                  /* in an escape sequence: 1 after ESC, then its letter */

	/* Lines finished and not in the file yet. */
	char lines[16384];
	int lines_length;

	/* The printout's file: "" until there is something on the page. */
	char file_path[512];
	long file_length;            /* up to the line under the carriage */
	int unsaved, failed;
	double last_printed;
};

static struct page adams, card = {.epson = 1};

/* The line feed's distance: N parts of an inch, of a size that depends on the
   printer's pins. */
enum spacing { SPACING_FIXED, SPACING_3, SPACING_A };

/* The Epson: where its head is, and how it prints. */
static struct epson {
	int x, y;                    /* paper.h's units */
	int left;                    /* the left margin */
	int length, bottom;          /* the page's, and its bottom margin */
	enum spacing spacing_kind;
	int spacing;
	int pins24;                  /* a program printed as on a 24 pin printer */

	int elite, micron, condensed, wide, wide_line;
	int bold, italic, underline;
	int script;                  /* 1: superscript, 2: subscript */
	int gap;                     /* more between letters */
	int tabs[32], n_tabs;        /* in letters; n_tabs -1: every 8 */

	int nlq;                     /* near letter quality, for ESC & only */
	int proportional;            /* for the program's own characters only */
	int own;                     /* print those in place of the printer's */
	int own_codes;               /* also those among the control codes */

	uint8_t args[3];             /* the escape's first bytes */
	int n_args;
	long skip;                   /* bytes left of what is left out */

	/* A line of a picture. */
	int columns;                 /* left of it */
	int column_bytes, column_step;
	uint8_t column[6];
	int n_column;
	uint8_t modes[4];            /* what ESC K, L, Y and Z are */
	int told;                    /* that a picture is being printed */

	/* The characters that ESC & is defining: from NEXT to LAST. */
	int defining, next, last;
	int n_defined;               /* this one's bytes so far */
	uint8_t about[3];            /* its first ones */
} epson;

/* The characters a program has drawn itself and sent to the printer. */
#define OWN_COLUMNS 42
static struct own {
	uint8_t columns;             /* 0: not drawn, the printer's own is used */
	uint8_t bytes;               /* in a column: 1, or 3 */
	uint8_t top;                 /* its first pin */
	uint8_t from, before, after; /* for proportional printing: its first column, and the */
	uint8_t width;               /* room before, for and after it */
	uint8_t dots[OWN_COLUMNS * 3];
} own[256];

/* ---- The file ------------------------------------------------------------------ */

/* Which of the two it is. */
static const char *name_of(const struct page *p)
{
	return p->epson ? "Parallel printer" : "ADAM printer";
}

static void give_up(struct page *p, const char *path)
{
	printf("%s: cannot write %s: %s\n", name_of(p), path, strerror(errno));
	if (!p->failed)
		osd_notify("The printout can't be saved");
	p->failed = TRUE;
	p->lines_length = 0;
	p->unsaved = FALSE;
}

int bmadam_printout_path(char *path, unsigned size, const char *type)
{
	char folder[256], label[BMADAM_CAPTURE_LABEL_MAX];
	unsigned number;
	bmadam_card_path(folder, sizeof folder, PRINT_FOLDER, "");
	folder[strlen(folder) - 1] = '\0';   /* the / at the end */
	if (mkdir(folder, 0777) != 0 && errno != EEXIST) {
		snprintf(path, size, "%s", folder);
		return FALSE;
	}
	number = bmadam_next_file_number(folder);
	if (number == 0 || number > BMADAM_CAPTURE_NUMBER_MAX) {
		snprintf(path, size, "%s", folder);
		return FALSE;
	}
	bmadam_media_label(label);
	snprintf(path, size, "%s/%0*u-%s.%s", folder, BMADAM_CAPTURE_NUMBER_WIDTH, number,
	         label, type);
	return TRUE;
}

static int new_file(struct page *p)
{
	char text[80];
	FILE *f;
	if (!bmadam_printout_path(p->file_path, sizeof p->file_path, "txt")) {
		give_up(p, p->file_path);
		p->file_path[0] = '\0';
		return FALSE;
	}
	f = fopen(p->file_path, "wb");
	if (f == NULL) {
		give_up(p, p->file_path);
		p->file_path[0] = '\0';
		return FALSE;
	}
	fclose(f);
	p->file_length = 0;
	printf("%s: printing to %s\n", name_of(p), p->file_path);
	snprintf(text, sizeof text, "Printing: %s", strrchr(p->file_path, '/') + 1);
	osd_notify(text);
	return TRUE;
}

/* Puts the finished lines in the file, and the one under the carriage as it
   is so far after them: the next time is written over it. The file is only
   open meanwhile, so the web UI can read it. */
static void save(struct page *p)
{
	FILE *f;
	int ok;
	if (!p->unsaved || p->failed)
		return;
	if (p->lines_length == 0 && p->row_length == 0)
		return;
	if (p->file_path[0] == '\0' && !new_file(p))
		return;
	f = fopen(p->file_path, "r+b");
	if (f == NULL) {
		give_up(p, p->file_path);
		return;
	}
	ok = fseek(f, p->file_length, SEEK_SET) == 0
	     && fwrite(p->lines, 1, (size_t) p->lines_length, f) == (size_t) p->lines_length
	     && fwrite(p->row, 1, (size_t) p->row_length, f) == (size_t) p->row_length;
	if (fclose(f) != 0 || !ok) {
		give_up(p, p->file_path);
		return;
	}
	p->file_length += p->lines_length;
	p->lines_length = 0;
	p->unsaved = FALSE;
}

/* ---- The page ------------------------------------------------------------------- */

static void add_line(struct page *p, const char *text, int n)
{
	p->unsaved = TRUE;
	if (p->lines_length + n + 1 > (int) sizeof p->lines)
		save(p);
	if (p->lines_length + n + 1 > (int) sizeof p->lines)
		return;         /* it can't be saved */
	memcpy(p->lines + p->lines_length, text, (size_t) n);
	p->lines_length += n;
	p->lines[p->lines_length++] = '\n';
}

/* The line under the carriage is done. Lines are two half lines apart; one
   and a half still has none between, and half a line is a superscript's. */
static void finish_row(struct page *p)
{
	int n = p->row_length;
	if (n == 0)
		return;
	p->row_length = 0;          /* before add_line(), which may save */
	add_line(p, p->row, n);
	memset(p->row, ' ', sizeof p->row);
	p->half_lines = 0;
}

static void feed(struct page *p, int halves)
{
	finish_row(p);
	if (p->half_lines < 2 * MAX_BLANK_LINES)
		p->half_lines += halves;
}

/* The first character on a line: the empty ones above it. None above the
   first line of a printout. */
static void start_row(struct page *p)
{
	static const char none[1];
	int blank = p->half_lines / 2 - 1;
	if (p->file_path[0] != '\0' || p->lines_length > 0)
		while (blank-- > 0)
			add_line(p, none, 0);
	p->half_lines = 0;
}

static void strike(struct page *p, char c)
{
	if (c != ' ' && p->column >= 0 && p->column < COLUMNS) {
		if (p->row_length == 0) {
			start_row(p);
			memset(p->row, ' ', sizeof p->row);
		}
		if (c != '_' || p->row[p->column] == ' ')
			p->row[p->column] = c;
		if (p->column >= p->row_length)
			p->row_length = p->column + 1;
		p->unsaved = TRUE;
	}
}

static void move(struct page *p, int by)
{
	p->column += by;
	if (p->column < -1)
		p->column = -1;
	if (p->column > COLUMNS)
		p->column = COLUMNS;
}

/* The ADAM's own printer. */
static void adams_byte(struct page *p, int c)
{
	c &= 0x7f;
	if (p->escape) {
		p->escape = FALSE;
		return;
	}
	switch (c) {
	case 0x08: move(p, p->leftwards ? 1 : -1); break;
	case 0x0a: feed(p, 2); break;
	case 0x0b: feed(p, 1); break;
	case 0x0c: feed(p, 2); break;
	case 0x0d: p->column = 0; break;
	case 0x0e: p->leftwards = TRUE; break;
	case 0x0f: p->leftwards = FALSE; break;
	case 0x1b: p->escape = TRUE; break;
	default:
		if (c < 0x20 || c == 0x7f)
			break;
		strike(p, (char) c);
		move(p, p->leftwards ? -1 : 1);
		break;
	}
}

/* ---- An Epson's codes -------------------------------------------------------------- */

static void epson_reset(void)
{
	epson.left = epson.x = 0;
	epson.length = 11 * PAPER_Y_INCH;
	epson.bottom = 0;
	epson.spacing_kind = SPACING_FIXED;
	epson.spacing = PAPER_Y_INCH / 6;
	epson.elite = epson.micron = epson.condensed = epson.wide = epson.wide_line = 0;
	epson.bold = epson.italic = epson.underline = epson.script = epson.gap = 0;
	epson.nlq = epson.proportional = epson.own = epson.own_codes = FALSE;
	epson.n_tabs = -1;
	memcpy(epson.modes, "\0\1\2\3", 4);
}

/* What the feeds' N is counted in: 1/216 inch, or 1/180 with 24 pins. */
static int epson_fine_step(void)
{
	return PAPER_Y_INCH / (epson.pins24 ? 180 : 216);
}

static int epson_spacing(void)
{
	switch (epson.spacing_kind) {
	case SPACING_3: return epson.spacing * epson_fine_step();
	case SPACING_A: return epson.spacing * PAPER_Y_INCH / (epson.pins24 ? 60 : 72);
	default: return epson.spacing;
	}
}

/* How wide a letter is: 10, 12 or 15 to the inch, and condensed 17 or 20. */
static int epson_pitch(void)
{
	int inch = PAPER_X_INCH;
	int pitch = epson.micron ? inch / 15 : epson.elite ? inch / (epson.condensed ? 20 : 12)
	            : epson.condensed ? inch * 7 / 120 : inch / 10;
	pitch += epson.gap * inch / (epson.pins24 ? 180 : 120);
	return epson.wide || epson.wide_line ? 2 * pitch : pitch;
}

/* The paper moves: up to the bottom margin, then to the next page. */
static void epson_feed(int by)
{
	epson.y += by;
	if (epson.y < 0)
		epson.y = 0;
	if (epson.y >= epson.length - epson.bottom) {
		/* Without a margin the lines go on over the fold. */
		epson.y = epson.bottom > 0 ? 0 : epson.y - epson.length;
		paper_next(epson.length);
	}
}

/* To the left margin, as after a line. */
static void epson_return(struct page *p)
{
	epson.x = epson.left;
	p->column = epson.left / (PAPER_X_INCH / 10);
}

static void epson_line(struct page *p)
{
	feed(p, 2);
	epson_feed(epson_spacing());
	epson_return(p);
	epson.wide_line = FALSE;
}

/* The head moved without a letter: the text's column is the one that is there. */
static void epson_move(struct page *p, int x)
{
	int pitch = epson_pitch();
	if (x < 0 || x > PAPER_WIDTH)
		return;
	epson.x = x;
	p->column = (x + pitch / 2) / pitch;
}

/* A letter's dot, ACROSS its left edge and BELOW its top as if nothing were
   small, raised or slanted: then as it is printed. */
static void epson_dot(int across, int below, int italic, int is_own)
{
	int pitch = epson_pitch(), x = epson.x + across, y = epson.y;
	if (italic)
		x += (PAPER_Y_INCH / 8 - below) * pitch / (PAPER_Y_INCH * 4 / 9);
	if (epson.script) {
		if (epson.script == 2)
			y += PAPER_Y_INCH / 18;
		below = below * 2 / 3;
	}
	y += below;
	paper_dot(x, y, PAPER_LETTER, is_own);
	if (epson.wide || epson.wide_line)
		paper_dot(x + pitch / 16, y, PAPER_LETTER, is_own);
	if (epson.bold)
		paper_dot(x + PAPER_X_INCH / 120, y, PAPER_LETTER, is_own);
}

/* One of the printer's letters, 8 dots wide and 10 high: its lowest two are
   below the line. */
static void epson_letter(int c, int italic)
{
	const uint8_t *shape = font_h19[c - 0x20];
	int pitch = epson_pitch(), row, i;
	for (row = 0; row < 10; row++)
		for (i = 0; i < 8; i++)
			if (shape[row] & 0x80 >> i)
				epson_dot(i * pitch / 8, row * (PAPER_Y_INCH / 72), italic, FALSE);
}

/* ---- The characters a program draws ---- */

/* How wide their columns are, in twelfths of a letter: a 24 pin printer's are
   finer. */
static int own_step(const struct own *o, int columns)
{
	return columns * epson_pitch() / (o->columns > 12 ? 36 : 12);
}

static int own_pitch(const struct own *o)
{
	if (!epson.proportional)
		return epson_pitch();
	return own_step(o, o->before + o->width + o->after);
}

/* The program's own character for the code C, or NULL. Those at the places of
   control codes have to be asked for (ESC I or ESC 6), and those of codes that
   the printer knows can't be printed. */
static const struct own *own_character(int c)
{
	static const uint8_t codes[] = {
		0x00, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x11, 0x12, 0x13,
		0x14, 0x18, 0x1b, 0x7f,
	};
	if (!epson.own || own[c].columns == 0 || memchr(codes, c, sizeof codes) != NULL)
		return NULL;
	if ((c & 0x7f) < 0x20 && !epson.own_codes)
		return NULL;
	return &own[c];
}

static void own_letter(const struct own *o, int italic)
{
	int first = epson.proportional ? o->from : 0;
	int columns = epson.proportional ? o->width : o->columns;
	int pin_down = PAPER_Y_INCH / (o->bytes == 1 ? 72 : epson.pins24 ? 180 : 144);
	int i, pin;
	for (i = 0; i < columns && first + i < o->columns; i++) {
		const uint8_t *column = o->dots + (first + i) * o->bytes;
		for (pin = 0; pin < o->bytes * 8; pin++)
			if (column[pin >> 3] & 0x80 >> (pin & 7))
				epson_dot(own_step(o, i + (epson.proportional ? o->before : 0)),
				          (o->top + pin) * pin_down, italic, TRUE);
	}
}

static void own_clear(void)
{
	memset(own, 0, sizeof own);
}

/* ESC &: the characters from FIRST to LAST follow. */
static void own_define(int first, int last)
{
	epson.defining = first <= last;
	epson.next = first;
	epson.last = last;
	epson.n_defined = 0;
}

/* One more byte of them. In draft: which columns and pins, then 11 columns of
   8 pins. In near letter quality, and with 24 pins: the room before it, how
   many columns, the room after it, then the columns with 3 bytes each. */
static void own_byte(int c)
{
	struct own *o = &own[epson.next];
	int fine = epson.nlq || epson.pins24;
	int header = fine ? 3 : 1, size, at;
	if (epson.n_defined < header) {
		epson.about[epson.n_defined++] = (uint8_t) c;
		if (epson.n_defined < header)
			return;
		memset(o, 0, sizeof *o);
		if (fine) {
			o->bytes = 3;
			o->columns = o->width = epson.about[1] < OWN_COLUMNS ? epson.about[1]
			                                                     : OWN_COLUMNS;
			o->before = epson.about[0] < OWN_COLUMNS ? epson.about[0] : 0;
			o->after = epson.about[2] < OWN_COLUMNS ? epson.about[2] : 0;
		} else {
			int to = c & 0x0f;
			o->bytes = 1;
			o->columns = 11;
			o->top = c & 0x80 ? 0 : 1;
			o->from = c >> 4 & 7;
			o->width = (uint8_t) (to > o->from && to < 12 ? to - o->from + 1 : 12 - o->from);
		}
	} else {
		at = epson.n_defined++ - header;
		if (at < (int) sizeof o->dots)
			o->dots[at] = (uint8_t) c;
	}
	size = fine ? epson.about[1] * 3 : 11;
	if (epson.n_defined < header + size)
		return;
	epson.n_defined = 0;
	if (epson.next++ == epson.last)
		epson.defining = FALSE;
}

/* The character of the code C. */
static void epson_strike(struct page *p, int c)
{
	const struct own *o = own_character(c);
	int italic = epson.italic || (o == NULL && c >= 0x80);
	int pitch = o != NULL ? own_pitch(o) : epson_pitch(), i;
	/* Past the right edge it goes on in the next line by itself.
	   (Orphanware's Fastpatch sends lines of just 80 and no line feed.) */
	if (epson.x + pitch > PAPER_WIDTH)
		epson_line(p);
	/* In the text it is the letter whose place it has. */
	strike(p, (char) ((c & 0x7f) < 0x20 ? ' ' : c & 0x7f));
	move(p, 1);
	if (o != NULL)
		own_letter(o, italic);
	else
		epson_letter(c & 0x7f, italic);
	if (epson.underline)
		for (i = 0; i < pitch; i += PAPER_X_INCH / 120)
			paper_dot(epson.x + i, epson.y + PAPER_Y_INCH / 8, PAPER_LETTER, FALSE);
	epson.x += pitch;
}

/* ---- Its pictures ---- */

/* A line of COLUMNS, as ESC * and MODE say: 8 pins high, or 24 from mode 32 on, or 48. */
static void epson_picture(int mode, int columns)
{
	static const struct {
		uint8_t mode, step;     /* from column to column */
	} modes[] = {
		{0, 12}, {1, 6}, {2, 6}, {3, 3}, {4, 9}, {5, 10}, {6, 8}, {7, 5},
		{32, 12}, {33, 6}, {38, 8}, {39, 4}, {40, 2}, {71, 4}, {72, 2}, {73, 2},
	};
	unsigned i;
	epson.columns = columns;
	epson.column_bytes = mode < 32 ? 1 : mode < 64 ? 3 : 6;
	epson.column_step = 12;
	for (i = 0; i < sizeof modes / sizeof modes[0]; i++)
		if (modes[i].mode == mode)
			epson.column_step = modes[i].step;
	epson.n_column = 0;
	if (mode >= 32)
		epson.pins24 = TRUE;
}

/* One more byte of it: a column is struck when it is whole, its top pin first. */
static void epson_picture_byte(struct page *p, int c, int nine_pins)
{
	int pins = epson.column_bytes * 8, i;
	int down = PAPER_Y_INCH / (epson.column_bytes == 6 ? 360 : epson.column_bytes == 3 ? 180
	                           : 72);
	epson.column[epson.n_column++] = (uint8_t) c;
	if (epson.n_column < epson.column_bytes)
		return;
	if (nine_pins) {
		/* The ninth is the second byte's lowest. */
		pins = 9;
		down = PAPER_Y_INCH / 72;
		epson.column[1] = (uint8_t) (epson.column[1] << 7);
	}
	for (i = 0; i < pins; i++)
		if (epson.column[i >> 3] & 0x80 >> (i & 7))
			paper_dot(epson.x, epson.y + i * down,
			          pins > 9 ? PAPER_FINE : PAPER_COARSE, TRUE);
	if (paper_has_picture() && !epson.told) {
		epson.told = TRUE;
		osd_notify("Printing a picture");
	}
	epson.n_column = 0;
	epson.x += epson.column_step;
	if (epson.x > PAPER_WIDTH)
		epson.x = PAPER_WIDTH;
	if (--epson.columns == 0)
		epson_move(p, epson.x);
}

/* ---- Its escape sequences ---- */

/* How many bytes ESC and LETTER have after them, before any data, or -1 for as many
   as there are up to a 0. */
static int epson_args(int letter)
{
	switch (letter) {
	case '!': case '-': case '/': case '3': case 'A': case 'C': case 'I': case 'J':
	case 'N': case 'Q': case 'R': case 'S': case 'U': case 'W': case 'a': case 'i':
	case 'j': case 'k': case 'l': case 'p': case 'q': case 'r': case 's': case 't':
	case 'w': case 'x': case ' ': case '%': case '+': case '~': case 0x19:
		return 1;
	case '\\': case '$': case '?': case 'c': case 'e': case 'f':
	case 'K': case 'L': case 'Y': case 'Z':
		return 2;
	case '*': case '^': case '&': case ':': case 'X': case '(':
		return 3;
	case 'B': case 'D': case 'b':
		return -1;
	default:
		return 0;
	}
}

static int is_on(int n)
{
	return n == 1 || n == '1';
}

/* ESC and LETTER, with all its bytes: A. */
static void epson_command(struct page *p, int letter, const uint8_t *a)
{
	int n = a[0] | a[1] << 8, by;
	switch (letter) {
	case '@': epson_reset(); p->column = 0; break;

	/* The letters. */
	case 'P': epson.elite = epson.micron = FALSE; break;
	case 'M': epson.elite = TRUE; epson.micron = FALSE; break;
	case 'g': epson.micron = TRUE; break;
	case 0x0e: epson.wide_line = TRUE; break;
	case 0x0f: epson.condensed = TRUE; break;
	case 'W': epson.wide = is_on(a[0]); break;
	case 'E': case 'G': epson.bold |= letter == 'E' ? 1 : 2; break;
	case 'F': case 'H': epson.bold &= letter == 'F' ? ~1 : ~2; break;
	case '4': epson.italic = TRUE; break;
	case '5': epson.italic = FALSE; break;
	case '-': epson.underline = is_on(a[0]); break;
	case 'S': epson.script = is_on(a[0]) ? 2 : 1; break;
	case 'T': epson.script = 0; break;
	case ' ': epson.gap = a[0] & 0x7f; break;
	case '!':
		epson.elite = (a[0] & 0x01) != 0;
		epson.micron = FALSE;
		epson.condensed = (a[0] & 0x04) != 0;
		epson.bold = a[0] >> 3 & 3;
		epson.wide = (a[0] & 0x20) != 0;
		epson.wide_line = FALSE;
		epson.italic = (a[0] & 0x40) != 0;
		epson.underline = (a[0] & 0x80) != 0;
		break;

	/* The paper. */
	case '0': case '1': case '2': case '+':
		epson.spacing_kind = SPACING_FIXED;
		epson.spacing = letter == '0' ? PAPER_Y_INCH / 8 : letter == '1'
		                ? PAPER_Y_INCH * 7 / 72 : letter == '2' ? PAPER_Y_INCH / 6
		                : a[0] * PAPER_Y_INCH / 360;
		break;
	case '3': case 'A':
		epson.spacing_kind = letter == '3' ? SPACING_3 : SPACING_A;
		epson.spacing = a[0];
		break;
	case 'J':
		/* It is a line feed of its own, unless it only moves by some dots. */
		by = a[0] * epson_fine_step();
		if (by >= PAPER_Y_INCH / 12)
			feed(p, 2);
		epson_feed(by);
		break;
	case 'j': epson_feed(-a[0] * epson_fine_step()); break;
	case 'C':
		/* In lines, or in inches after a 0. */
		n = a[0] != 0 ? a[0] * epson_spacing() : a[1] * PAPER_Y_INCH;
		if (n >= PAPER_Y_INCH && n > epson.y)
			epson.length = n < PAPER_LENGTH_MAX ? n : PAPER_LENGTH_MAX;
		epson.bottom = 0;
		break;
	case 'N':
		n = a[0] * epson_spacing();
		if (n < epson.length)
			epson.bottom = n;
		break;
	case 'O': epson.bottom = 0; break;

	/* Across it. */
	case 'l':
		n = a[0] * epson_pitch();
		if (n < PAPER_WIDTH) {
			epson.left = n;
			epson_move(p, n);
		}
		break;
	case '$': epson_move(p, epson.left + n * (PAPER_X_INCH / 60)); break;
	case '\\':
		by = n < 0x8000 ? n : n - 0x10000;
		epson_move(p, epson.x + by * (PAPER_X_INCH / (epson.pins24 ? 180 : 120)));
		break;

	/* Pictures. */
	case 'K': epson_picture(epson.modes[0], n); break;
	case 'L': epson_picture(epson.modes[1], n); break;
	case 'Y': epson_picture(epson.modes[2], n); break;
	case 'Z': epson_picture(epson.modes[3], n); break;
	case '*': epson_picture(a[0], a[1] | a[2] << 8); break;
	case '^':
		epson_picture(a[0] == 1 ? 1 : 0, a[1] | a[2] << 8);
		epson.column_bytes = 2;
		break;
	case '?':
		if (a[0] == 'K' || a[0] == 'L')
			epson.modes[a[0] - 'K'] = a[1];
		else if (a[0] == 'Y' || a[0] == 'Z')
			epson.modes[2 + a[0] - 'Y'] = a[1];
		break;

	/* The characters that the program draws itself. One it hasn't drawn is the
	   printer's, so copying those first (ESC :) only clears the program's. */
	case '&': own_define(a[1], a[2]); break;
	case ':': own_clear(); break;
	case '%': epson.own = is_on(a[0]); break;
	case '6': epson.own_codes = TRUE; break;
	case '7': epson.own_codes = FALSE; break;
	case 'I': epson.own_codes = is_on(a[0]); break;
	case 'x': epson.nlq = is_on(a[0]); break;
	case 'p': epson.proportional = is_on(a[0]); break;

	/* Other data: left out. */
	case '(': epson.skip = a[1] | a[2] << 8; break;
	}
}

static void epson_escape(struct page *p, int c)
{
	int letter = p->escape, n;
	if (letter == 1) {
		static const uint8_t none[3];
		p->escape = c > 1 ? c : 0;
		memset(epson.args, 0, sizeof epson.args);
		epson.n_args = 0;
		if (c == 'D')
			epson.n_tabs = 0;
		if (epson_args(c) == 0) {
			p->escape = 0;
			epson_command(p, c, none);
		}
		return;
	}
	n = epson_args(letter);
	if (n < 0) {
		if (c == 0 && (letter != 'b' || epson.n_args > 0))
			p->escape = 0;
		else if (letter == 'D' && epson.n_tabs < 32)
			epson.tabs[epson.n_tabs++] = c;
		epson.n_args = 1;
		return;
	}
	epson.args[epson.n_args++] = (uint8_t) c;
	/* ESC C 0 n: the page in inches. */
	if (epson.n_args < n || (letter == 'C' && c == 0 && epson.n_args == 1))
		return;
	p->escape = 0;
	epson_command(p, letter, epson.args);
}

static void epson_tab(struct page *p)
{
	int pitch = epson_pitch(), at = (epson.x - epson.left) / pitch, to = -1, i;
	if (epson.n_tabs < 0)
		to = at + 8 - at % 8;
	for (i = 0; i < epson.n_tabs && to < 0; i++)
		if (epson.tabs[i] > at)
			to = epson.tabs[i];
	if (to >= 0)
		epson_move(p, epson.left + to * pitch);
}

static void epson_byte(struct page *p, int c)
{
	if (epson.skip > 0) {
		epson.skip--;
		return;
	}
	if (epson.defining) {
		own_byte(c);
		return;
	}
	if (epson.columns > 0) {
		epson_picture_byte(p, c, epson.column_bytes == 2);
		return;
	}
	if (p->escape) {
		epson_escape(p, c);
		return;
	}
	if (own_character(c) != NULL) {
		epson_strike(p, c);
		return;
	}
	switch (c & 0x7f) {
	case 0x08:
		if (epson.x - epson_pitch() >= epson.left) {
			epson.x -= epson_pitch();
			move(p, -1);
		}
		break;
	case 0x09: epson_tab(p); break;
	case 0x0a: case 0x0b: epson_line(p); break;
	case 0x0c:
		feed(p, 2);
		paper_next(epson.length);
		epson.y = 0;
		epson_return(p);
		epson.wide_line = FALSE;
		break;
	case 0x0d: epson_return(p); break;
	case 0x0e: epson.wide_line = TRUE; break;
	case 0x0f: epson.condensed = TRUE; break;
	case 0x12: epson.condensed = FALSE; break;
	case 0x14: epson.wide_line = FALSE; break;
	case 0x1b: p->escape = 1; break;
	default:
		/* The upper half is the same characters in italics. */
		if ((c & 0x7f) >= 0x20 && c != 0x7f && c != 0xff)
			epson_strike(p, c);
		break;
	}
}

static void print_on(struct page *p, const uint8_t *data, int n)
{
	int i;
	p->last_printed = host_time();
	if (p->epson && epson.length == 0)
		epson_reset();
	for (i = 0; i < n; i++)
		if (p->epson)
			epson_byte(p, data[i]);
		else
			adams_byte(p, data[i]);
}

void bmadam_printer_data(void *ud, const uint8_t *data, int n)
{
	(void) ud;
	print_on(&adams, data, n);
}

void bmadam_printer_card_data(void *ud, const uint8_t *data, int n)
{
	(void) ud;
	print_on(&card, data, n);
}

/* ---- Printouts ------------------------------------------------------------------- */

static void finish(struct page *p)
{
	finish_row(p);
	save(p);
	if (p->file_path[0] != '\0')
		printf("%s: finished %s\n", name_of(p), p->file_path);
	p->file_path[0] = '\0';
	p->file_length = 0;
	p->lines_length = 0;
	p->half_lines = 0;
	p->failed = FALSE;
	/* The carriage stays where it is: the program thinks it is there. But a
	   sequence for the card isn't gone on with: what comes next may be another
	   program's. */
	if (p->epson) {
		p->escape = 0;
		epson.skip = epson.columns = epson.defining = 0;
		epson.told = epson.pins24 = FALSE;
		paper_next(epson.length);
		epson.y = 0;
	}
}

void bmadam_printer_finish(void)
{
	finish(&adams);
	finish(&card);
}

static void poll(struct page *p)
{
	save(p);
	if (p->epson && host_time() - p->last_printed >= PICTURE_SECONDS)
		paper_save(epson.length);
	if ((p->file_path[0] != '\0' || p->failed || (p->epson && paper_has_picture()))
	    && host_time() - p->last_printed >= IDLE_SECONDS)
		finish(p);
}

void bmadam_printer_poll(void)
{
	poll(&adams);
	poll(&card);
}
