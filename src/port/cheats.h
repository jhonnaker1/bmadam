/*
 * cheats.h - cheats: numbers kept as they are in a program's memory (cheats.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_CHEATS_H_
#define BMADAM_CHEATS_H_

#include <stddef.h>
#include <stdint.h>

#define CHEAT_FOLDER "cheats"
#define CHEAT_EXT "cht"
#define CHEATS_MAX 100
#define CHEAT_NAME_MAX 80

/* All between frames, on the emulator's core. WHY gets the reason, for people. */

struct cheat {
	char name[CHEAT_NAME_MAX];
	uint16_t address;           /* the Z80's */
	uint32_t value;
	uint8_t bytes;              /* 1, 2 or 4 of them */
	uint8_t mask;               /* the bits of a byte that it sets */
	uint8_t big_endian;
	uint16_t repeat, address_step, value_step;
	uint8_t file;               /* which it is from */
	uint8_t on;
};

/* After each frame: writes the cheats that are on. */
void bmadam_cheats_frame(void);

/* The program the cheats are for: the cartridge that runs, or what was in the ADAM's
   drives when it last started. */
const char *bmadam_cheats_program(void);
/* Reads the card's cheats for it again; those that are on stay on. How many there are,
   and each. */
int bmadam_cheats_load(void);
const struct cheat *bmadam_cheat(int i);
void bmadam_cheat_set(int i, int on);
/* Reads the ones in a file that doesn't have the program's name too, until another
   program runs. FALSE if it has none that can be used. */
int bmadam_cheats_use_file(const char *path, char *why, size_t why_size);
/* Whether BMAdam made it, and so can delete it; and that. */
int bmadam_cheat_is_own(int i);
int bmadam_cheat_delete(int i);

/* Looking for the place in memory of a number. Starting takes every place; each search
   leaves those whose number did that since the last one. */
enum cheat_search {
	SEARCH_DOWN_1, SEARCH_UP_1, SEARCH_DOWN, SEARCH_UP, SEARCH_SAME, SEARCH_CHANGED,
	SEARCH_IS                   /* N, in one of the ways games keep one */
};
void bmadam_search_start(void);
int bmadam_search_going(void);
void bmadam_search(enum cheat_search how, int n);
int bmadam_search_left(void);
/* The I-th of them. */
int bmadam_search_place(int i, uint16_t *address, int *value);
/* Makes a cheat of one, on the card, and switches it on. */
int bmadam_cheat_add(const char *name, uint16_t address, int value, char *why, size_t why_size);

#endif /* BMADAM_CHEATS_H_ */
