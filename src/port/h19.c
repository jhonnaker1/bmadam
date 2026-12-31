/*
 * h19.c - the terminal in the ADAM's 80-column units: a Heath H19.
 *
 * Eve's VD-MB and Orphanware's 80-column unit are terminals with a serial port
 * for the ADAM and a video output of their own. Both do what Heath's H19 does:
 * 24 lines of 80 characters and a 25th that doesn't scroll, controlled with
 * escape sequences. From documents, and no emulator's source: the VD-MB's
 * manual (its table of sequences, the cursor's modes and Eve's own ESC f and
 * ESC g), the manual of ROMAC's H19MK101, a board that is an H19 as well (the
 * rest of the sequences, what ESC Y does with a line or column there isn't, the
 * 8x10 cell), the notes on programming the H19 of the Society of Eight Bit
 * Computer Heathkitters (insert and delete line, the tab stops, the 25th line)
 * and TDOS's manual.
 *
 * Where they don't say, or differ:
 *   - a character in column 80 leaves the cursor there, and the next one goes
 *     to the next line (unless ESC w), so a full last line doesn't scroll
 *   - erasing, inserting or deleting on line 25 changes only that line, and
 *     from the others doesn't change it
 *   - the keypad's modes, hold screen and sending the screen to the computer
 *     aren't here: nothing for the ADAM was found to use them. Their sequences
 *     do nothing.
 *
 * An H19 has an ANSI mode too, from ESC < to ESC [ ? 2 h. Here the codes that start
 * with ESC [ work in both modes (it is hold screen otherwise), as a modem program
 * passes on what a bulletin board sends and doesn't switch. They are those of
 * ECMA-48 and, where it leaves room, what boards made for a PC expect: ESC [ 2 J
 * goes to the top as well. There are no colours: dark letters on a light ground are
 * in reverse. ESC [ 12 m, which no H19 had, is for the characters that a PC draws
 * with (see bbs_text.c), made of the H19's own.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <string.h>

#include "font_h19.h"
#include "h19.h"

/* A cell: a character's place in font_h19, and how it is shown. */
#define BLANK     0
#define GRAPHICS  95        /* the first of the graphics characters */
#define SHADE     (GRAPHICS + 33)       /* a PC's, a quarter of the dots */
#define REVERSE   0x100
#define UNDERLINE 0x200     /* the cursor, when it is a line: only drawn[] */

#define LAST (H19_ROWS - 1) /* line 25 */
#define BLINK_FRAMES 16

static uint16_t cells[H19_ROWS][H19_COLS];
static uint16_t drawn[H19_ROWS][H19_COLS];
static int row, col, saved_row, saved_col;
static int line25, reverse, graphics, insert, wrap, auto_lf, auto_cr;
static int cursor_on, cursor_block, cursor_blinks;
static int past_end;        /* the last character went into column 80 */
static int is_eve;
static int state;           /* in an escape sequence: ESC, or its letter */
static int first;           /* ESC Y's first byte, or -1 */
/* ANSI's: */
#define NUMBERS 16
static int ansi;            /* the mode: what an ESC and a letter do */
static int numbers[NUMBERS], number_count, question;    /* of an ESC [ so far */
static int fore, back, swapped, pc;
static int events;
static uint8_t answers[64];
static unsigned answers_in, answers_out;

static void erase(int r, int from, int to)
{
	for (; from < to; from++)
		cells[r][from] = BLANK;
}

static void reset(void)
{
	memset(cells, 0, sizeof cells);
	row = col = saved_row = saved_col = 0;
	line25 = reverse = graphics = insert = auto_lf = auto_cr = past_end = 0;
	wrap = cursor_on = cursor_blinks = 1;
	cursor_block = is_eve;
	ansi = back = swapped = pc = 0;
	fore = 7;
}

void h19_power(int eve)
{
	is_eve = eve;
	state = events = 0;
	answers_in = answers_out = 0;
	reset();
}

static int clamp(int v, int n)
{
	return v < 0 ? 0 : v < n ? v : n - 1;
}

/* For a snapshot. What was drawn is no part of it: draw it all after loading. */
void h19_state(struct snapshot_io *io)
{
	int r;
	for (r = 0; r < H19_ROWS; r++)
		SNAP_NUMBERS(io, cells[r]);
	SNAP(io, row); SNAP(io, col); SNAP(io, saved_row); SNAP(io, saved_col);
	SNAP(io, line25); SNAP(io, reverse); SNAP(io, graphics); SNAP(io, insert);
	SNAP(io, wrap); SNAP(io, auto_lf); SNAP(io, auto_cr);
	SNAP(io, cursor_on); SNAP(io, cursor_block); SNAP(io, cursor_blinks);
	SNAP(io, past_end); SNAP(io, is_eve); SNAP(io, state); SNAP(io, first); SNAP(io, events);
	SNAP_BYTES(io, answers); SNAP(io, answers_in); SNAP(io, answers_out);
	if (io->version >= 3) {
		SNAP(io, ansi); SNAP_NUMBERS(io, numbers); SNAP(io, number_count);
		SNAP(io, question); SNAP(io, fore); SNAP(io, back); SNAP(io, swapped); SNAP(io, pc);
	}
	if (io->way != SNAPSHOT_LOAD)
		return;
	/* Whatever the file says, inside the font and the screen. */
	for (r = 0; r < H19_ROWS * H19_COLS; r++) {
		uint16_t *cell = &cells[r / H19_COLS][r % H19_COLS];
		*cell &= REVERSE | 0xff;
		if ((*cell & 0xff) >= sizeof font_h19 / sizeof font_h19[0])
			*cell = BLANK;
	}
	row = clamp(row, H19_ROWS);
	saved_row = clamp(saved_row, H19_ROWS);
	col = clamp(col, H19_COLS);
	saved_col = clamp(saved_col, H19_COLS);
	number_count = clamp(number_count, NUMBERS);
}

/* Moves lines FROM to 24 down one, or up one, over line FROM. */
static void lines_down(int from)
{
	memmove(cells[from + 1], cells[from], (size_t) (LAST - 1 - from) * sizeof cells[0]);
	erase(from, 0, H19_COLS);
}

static void lines_up(int from)
{
	memmove(cells[from], cells[from + 1], (size_t) (LAST - 1 - from) * sizeof cells[0]);
	erase(LAST - 1, 0, H19_COLS);
}

static void move(int r, int c)
{
	row = r;
	col = c;
	past_end = 0;
}

static void line_feed(void)
{
	past_end = 0;
	if (row < LAST - 1)
		row++;
	else if (row == LAST - 1)
		lines_up(0);
}

/* A PC's characters 176 to 223, as the H19's graphics characters: a capital is one
   in reverse, '#' is all ink, and '.' and ':' are the light and the dark shade. Two
   lines are one. */
static int pc_glyph(uint8_t c)
{
	static const char like[] = ".i:`tttcct`cdddceusvabvvefusvabuusseeffbbdf#PQqp";
	char l = like[c - 0x30];
	switch (l) {
	case '#': return BLANK | REVERSE;
	case '.': return SHADE;
	case ':': return SHADE | REVERSE;
	default:  return l < 'a' && l != '`' ? (GRAPHICS + l + 0x20 - 0x5e) | REVERSE
		         : GRAPHICS + l - 0x5e;
	}
}

static void print(uint8_t c)
{
	int glyph = c - 0x20;
	if (pc && c >= 0x30 && c < 0x60)
		glyph = pc_glyph(c);
	else if (graphics && c >= 0x5e)
		glyph = GRAPHICS + c - 0x5e;
	if (past_end && wrap) {
		col = 0;
		line_feed();
	}
	if (insert)
		memmove(&cells[row][col + 1], &cells[row][col],
		        (size_t) (H19_COLS - 1 - col) * sizeof cells[0][0]);
	cells[row][col] = (uint16_t) (glyph ^ (reverse ? REVERSE : 0));
	if (col < H19_COLS - 1)
		col++;
	else
		past_end = 1;
}

static void answer(uint8_t c)
{
	if (answers_in - answers_out < sizeof answers)
		answers[answers_in++ % sizeof answers] = c;
}

int h19_answer(void)
{
	return answers_out == answers_in ? -1 : answers[answers_out++ % sizeof answers];
}

int h19_events(void)
{
	int e = events;
	events = 0;
	return e;
}

/* ESC x and ESC y: a mode on or off. */
static void mode(uint8_t c, int on)
{
	switch (c) {
	case '0': cursor_blinks = on; break;    /* Eve's */
	case '1':
		if (on != line25)
			erase(LAST, 0, H19_COLS);
		line25 = on;
		if (!on && row == LAST)
			move(0, 0);
		break;
	case '4': cursor_block = on; break;
	case '5': cursor_on = !on; break;
	case '8': auto_lf = on; break;
	case '9': auto_cr = on; break;
	default: break;
	}
}

static void escape(uint8_t c)
{
	int r;
	state = 0;
	if (ansi) {
		static const char ansi_letters[] = "DEM78[(#)\033", heath[] = "\n\rIjk[(((\033";
		const char *at = c != 0 ? strchr(ansi_letters, c) : NULL;
		if (at == NULL)
			return;
		if (c == 'E')
			move(row, 0);
		if (c == 'D' || c == 'E') {
			line_feed();
			return;
		}
		c = (uint8_t) heath[at - ansi_letters];
	}
	switch (c) {
	/* The cursor */
	case 'H': move(0, 0); break;
	case 'A': move(row > 0 && row < LAST ? row - 1 : row, col); break;
	case 'B': move(row < LAST - 1 ? row + 1 : row, col); break;
	case 'C': move(row, col < H19_COLS - 1 ? col + 1 : col); break;
	case 'D': move(row, col > 0 ? col - 1 : col); break;
	case 'I':
		if (row == 0)
			lines_down(0);
		move(row > 0 && row < LAST ? row - 1 : row, col);
		break;
	case 'j': saved_row = row; saved_col = col; break;
	case 'k': move(saved_row == LAST && !line25 ? row : saved_row, saved_col); break;
	case 'n':
		answer(0x1b);
		answer('Y');
		answer((uint8_t) (row + 0x20));
		answer((uint8_t) (col + 0x20));
		break;

	/* Erasing and editing */
	case 'E':
		if (row == LAST) {
			erase(LAST, 0, H19_COLS);
			move(LAST, 0);
			break;
		}
		for (r = 0; r < LAST; r++)
			erase(r, 0, H19_COLS);
		move(0, 0);
		break;
	case 'J':
		erase(row, col, H19_COLS);
		for (r = row + 1; r < LAST; r++)
			erase(r, 0, H19_COLS);
		break;
	case 'b':
		erase(row, 0, col + 1);
		for (r = 0; row < LAST && r < row; r++)
			erase(r, 0, H19_COLS);
		break;
	case 'K': erase(row, col, H19_COLS); break;
	case 'l': erase(row, 0, H19_COLS); break;
	case 'o': erase(row, 0, col + 1); break;
	case 'L':
	case 'M':
		if (row == LAST)
			erase(LAST, 0, H19_COLS);
		else if (c == 'L')
			lines_down(row);
		else
			lines_up(row);
		move(row, 0);
		break;
	case 'N':
		memmove(&cells[row][col], &cells[row][col + 1],
		        (size_t) (H19_COLS - 1 - col) * sizeof cells[0][0]);
		cells[row][H19_COLS - 1] = BLANK;
		break;
	case '@': insert = 1; break;
	case 'O': insert = 0; break;

	/* Modes */
	case 'p': reverse = 1; break;
	case 'q': reverse = 0; break;
	case 'F': graphics = 1; break;
	case 'G': graphics = 0; break;
	case 'v': wrap = 1; break;
	case 'w': wrap = 0; break;
	case 'z': reset(); break;
	case 'Z':
		answer(0x1b);
		answer('/');
		answer('K');
		break;
	case 'f':
	case 'g':
		if (is_eve)
			events = (events & H19_BELL) | (c == 'f' ? H19_SHOW_SELF : H19_SHOW_ADAM);
		break;

	/* Those with more to come */
	case 'Y':
		first = -1;
		state = c;
		break;
	case 'x':
	case 'y':
	case 'r':       /* the speed, which the serial port doesn't mind */
		state = c;
		break;
	case '[':
		memset(numbers, 0, sizeof numbers);
		number_count = question = 0;
		state = c;
		break;
	case '(':       /* ANSI's character sets: one more */
	case 0x1b: state = c; break;
	case '<': ansi = 1; break;
	default: break;
	}
}

/* ---- ANSI ------------------------------------------------------------------ */

/* ESC [ and numbers and m: how characters look. */
static void ansi_look(void)
{
	int i;
	for (i = 0; i <= number_count; i++) {
		int n = numbers[i];
		if (n == 0) {
			fore = 7;
			back = swapped = 0;
		} else if (n == 7 || n == 27) {
			swapped = n == 7;
		} else if (n == 10 || n == 12) {
			pc = n == 12;
		} else if (n >= 30 && n < 38) {
			fore = n - 30;
		} else if (n == 39) {
			fore = 7;
		} else if (n >= 40 && n < 48) {
			back = n - 40;
		} else if (n == 49) {
			back = 0;
		} else if (n == 38 || n == 48) {
			break;          /* a colour of 256 */
		}
	}
	/* Green (2) and what has green in it is light; black, red and blue are dark. */
	reverse = swapped ^ ((back & 2) && !(fore & 2));
}

static void ansi_mode(int on)
{
	for (; number_count >= 0; number_count--) {
		int n = numbers[number_count];
		if (question && n == 2)
			ansi = !on;
		else if (question && n == 7)
			wrap = on;
		else if (question && n == 25)
			cursor_on = on;
		else if (!question && n == 4)
			insert = on;
	}
	number_count = 0;
}

static void answer_number(int n)
{
	if (n >= 10)
		answer((uint8_t) ('0' + n / 10));
	answer((uint8_t) ('0' + n % 10));
}

/* As ESC and the letter, N times. */
static void repeat(uint8_t c, int n)
{
	int in_ansi = ansi;
	ansi = 0;
	for (n = clamp(n, H19_COLS + 1); n > 0; n--)
		escape(c);
	ansi = in_ansi;
}

static void ansi_last(uint8_t c)
{
	int n = numbers[0], at_least_1 = n > 0 ? n : 1, was = col;
	switch (c) {
	case 'A': case 'B': case 'C': case 'D':
		repeat(c, at_least_1);
		break;
	case 'E': case 'F':
		repeat(c == 'E' ? 'B' : 'A', at_least_1);
		move(row, 0);
		break;
	case 'G': move(row, clamp(at_least_1 - 1, H19_COLS)); break;
	case 'd': move(clamp(at_least_1 - 1, LAST), col); break;
	case 'H':
	case 'f':
		move(clamp(at_least_1 - 1, LAST),
		     clamp(number_count > 0 && numbers[1] > 0 ? numbers[1] - 1 : 0, H19_COLS));
		break;
	case 's': repeat('j', 1); break;
	case 'u': repeat('k', 1); break;
	case 'J': repeat(n == 0 ? 'J' : n == 1 ? 'b' : 'E', 1); break;
	case 'K': repeat(n == 0 ? 'K' : n == 1 ? 'o' : 'l', 1); break;
	case 'L': case 'M':
		repeat(c, at_least_1);
		move(row, was);
		break;
	case 'P': repeat('N', at_least_1); break;
	case 'X': erase(row, col, clamp(col + at_least_1, H19_COLS + 1)); break;
	case '@':
		for (n = clamp(at_least_1, H19_COLS - col + 1); n > 0; n--) {
			memmove(&cells[row][col + 1], &cells[row][col],
			        (size_t) (H19_COLS - 1 - col) * sizeof cells[0][0]);
			cells[row][col] = BLANK;
		}
		break;
	case 'S': case 'T':
		for (n = clamp(at_least_1, LAST + 1); n > 0; n--)
			if (c == 'S')
				lines_up(0);
			else
				lines_down(0);
		break;
	case 'm':
		if (!question)
			ansi_look();
		break;
	case 'h': case 'l': ansi_mode(c == 'h'); break;
	case 'n':
		if (n != 5 && n != 6)
			break;
		answer(0x1b);
		answer('[');
		if (n == 6) {
			answer_number(row + 1);
			answer(';');
			answer_number(col + 1);
		} else {
			answer('0');
		}
		answer(n == 6 ? 'R' : 'n');
		break;
	default: break;
	}
}

/* A byte after ESC [. */
static void ansi_receive(uint8_t c)
{
	if (c >= '0' && c <= '9') {
		if (numbers[number_count] < 1000)
			numbers[number_count] = numbers[number_count] * 10 + c - '0';
	} else if (c == ';') {
		if (number_count < NUMBERS - 1)
			number_count++;
	} else if (c >= 0x3c && c <= 0x3f) {
		question = 1;
	} else if (c >= 0x40 && c < 0x7f) {
		state = 0;
		ansi_last(c);
	}
}

static void control(uint8_t c)
{
	switch (c) {
	case 0x07: events |= H19_BELL; break;
	case 0x08: move(row, col > 0 ? col - 1 : col); break;
	case 0x09:
		/* Every eight columns, and then each of the last. */
		if (col < H19_COLS - 1)
			move(row, col >= 72 ? col + 1 : (col / 8 + 1) * 8);
		break;
	case 0x0a:
		line_feed();
		if (auto_cr)
			col = 0;
		break;
	case 0x0d:
		move(row, 0);
		if (auto_lf)
			line_feed();
		break;
	case 0x1b: state = 0x1b; break;
	default: break;
	}
}

void h19_receive(uint8_t c)
{
	c &= 0x7f;
	switch (state) {
	case 0:
		if (c < 0x20)
			control(c);
		else if (c < 0x7f)
			print(c);
		break;
	case 0x1b:
		escape(c);
		break;
	case '[':
		if (c < 0x20)
			control(c);
		else
			ansi_receive(c);
		break;
	case '(':
		state = 0;
		break;
	case 'Y':
		if (first < 0) {
			first = c;
			break;
		}
		state = 0;
		if (first >= 0x20 && first < 0x20 + LAST + (line25 != 0))
			row = first - 0x20;
		move(row, c >= 0x20 && c < 0x20 + H19_COLS ? c - 0x20 : H19_COLS - 1);
		break;
	default:
		if (state != 'r')
			mode(c, state == 'x');
		state = 0;
		break;
	}
}

/* ---- Drawing --------------------------------------------------------------- */

/* A line of a cell's picture: its eight pixels, the leftmost in bit 7. */
static uint8_t cell_line(uint16_t cell, int line)
{
	uint8_t bits = font_h19[cell & 0xff][line];
	if ((cell & UNDERLINE) && line == 9)
		bits = 0xff;
	return cell & REVERSE ? (uint8_t) ~bits : bits;
}

int h19_draw(uint16_t *pixels, int pitch, uint16_t ink, uint16_t paper, int all, unsigned frame)
{
	int r, c, line, x, changed = 0;
	int cursor = cursor_on && (!cursor_blinks || (frame / BLINK_FRAMES) % 2 == 0);
	for (r = 0; r < H19_ROWS; r++) {
		for (c = 0; c < H19_COLS; c++) {
			uint16_t cell = cells[r][c];
			if (cursor && r == row && c == col)
				cell ^= cursor_block ? REVERSE : UNDERLINE;
			if (!all && cell == drawn[r][c])
				continue;
			drawn[r][c] = cell;
			changed = 1;
			for (line = 0; line < 10; line++) {
				uint16_t *p = pixels + (r * 20 + line * 2) * pitch + c * 8;
				uint8_t bits = cell_line(cell, line);
				for (x = 0; x < 8; x++)
					p[x] = p[pitch + x] = bits & (0x80 >> x) ? ink : paper;
			}
		}
	}
	return changed;
}

void h19_line(int y, uint8_t *out)
{
	int c, x;
	for (c = 0; c < H19_COLS; c++) {
		uint8_t bits = cell_line(drawn[y / 20][c], y % 20 / 2);
		for (x = 6; x >= 0; x -= 2)
			*out++ = (uint8_t) ((bits >> (x + 1) & 1) << 4 | (bits >> x & 1));
	}
}

void h19_text(char *out, unsigned size)
{
	unsigned at = 0;
	int r, c;
	if (size == 0)
		return;
	for (r = 0; r < H19_ROWS && at + H19_COLS + 2 < size; r++) {
		for (c = 0; c < H19_COLS; c++) {
			int glyph = cells[r][c] & 0xff;
			out[at++] = (char) (glyph == SHADE ? '.' : glyph < GRAPHICS ? glyph + 0x20
			                    : glyph - GRAPHICS + 0x5e);
		}
		while (at > 0 && out[at - 1] == ' ')
			at--;
		out[at++] = '\n';
	}
	out[at] = '\0';
}
