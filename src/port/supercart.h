/*
 * supercart.h - Opcode's Super Game Cartridge (supercart.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_SUPERCART_H_
#define BMADAM_SUPERCART_H_

#include <stdint.h>

struct snapshot_io;

/* Whether the image of a cartridge over 32K, in whole 16K banks, is one and not a
   MegaCart. */
int supercart_is(const uint8_t *image, uint32_t size);

/* The cartridge of IMAGE, which stays the caller's and is written to: of SIZE bytes,
   in whole 8K banks. NULL for none. */
void supercart_insert(uint8_t *image, uint32_t size);
/* The banks there are at power on. */
void supercart_reset(void);

/* The Z80's bus: OFFSET is from 8000H. */
uint8_t supercart_read(uint16_t offset);
void supercart_write(uint16_t offset, uint8_t value);

/* The banks and where the chip is in a command, for a snapshot. What the game has saved
   isn't part of it: as with a disk, a snapshot doesn't take it back. */
void supercart_state(struct snapshot_io *io);

/* ---- What the games save ---- */

/* The folder for it; NULL, as at first, keeps nothing. */
void supercart_folder(const char *folder);
/* Puts what was saved back in the cartridge just inserted. SUM is the CRC-32 of its
   image, by which it is known; a new file is named after PATH too. */
void supercart_load(const char *path, uint32_t sum);
/* Saves it if there is something new: once the game has stopped writing for a call,
   or at once with NOW. -1 if it couldn't be; it is tried again the next time there is
   something new. */
int supercart_save(int now);

#endif /* BMADAM_SUPERCART_H_ */
