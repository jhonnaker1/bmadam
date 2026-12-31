/*
 * paper.h - the page in the printer card's printer, dot by dot (paper.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_PAPER_H_
#define BMADAM_PAPER_H_

/* Positions on the page: units that all the printer's steps are whole numbers of.
   Across from the print head's left edge, down from the page's top. */
#define PAPER_X_INCH 720
#define PAPER_Y_INCH 1080
#define PAPER_WIDTH (8 * PAPER_X_INCH)     /* what the head reaches */
#define PAPER_LENGTH_MAX (22 * PAPER_Y_INCH)

enum paper_dot {
	PAPER_FINE,             /* a 24 pin printer's */
	PAPER_LETTER,           /* a letter's: between the two */
	PAPER_COARSE            /* a 9 pin printer's */
};

/* Strikes a dot. PICTURE: it is a picture's, so the page is worth saving. Dots off
   the page's sides are left out; one just below it goes on the next. */
void paper_dot(int x, int y, enum paper_dot size, int picture);

/* Has the page a picture's dots? */
int paper_has_picture(void);

/* Saves the page as it is so far, if it has a picture and changed: LENGTH of it.
   Again: over the same file. FALSE if it can't be saved, which is said once. */
int paper_save(int length);

/* The page is done: saved, if it has a picture, and out of the printer. */
void paper_next(int length);

#endif /* BMADAM_PAPER_H_ */
