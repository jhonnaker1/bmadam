/*
 * printer.h - the ADAM's printers, as text files on the card (printer.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_PRINTER_H_
#define BMADAM_PRINTER_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A new file's path in printouts, of TYPE ("txt"), with the next number: the folder is
   made. FALSE: it can't be, and PATH is the folder's. */
int bmadam_printout_path(char *path, unsigned size, const char *type);

/* What the ADAM prints (adamcore's printer call): N bytes. */
void bmadam_printer_data(void *ud, const uint8_t *data, int n);
/* What it sends to the parallel printer card. */
void bmadam_printer_card_data(void *ud, const uint8_t *data, int n);
/* Once a second: writes what is new to the SD card, and ends a printout that
   nothing was added to for a minute. */
void bmadam_printer_poll(void);
/* The paper is taken out: what is printed next goes in a new file. */
void bmadam_printer_finish(void);

#ifdef __cplusplus
}
#endif

#endif /* BMADAM_PRINTER_H_ */
