/*
 * modem.h - calls with Coleco's ADAMLink modem, over the network (modem.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_MODEM_H_
#define BMADAM_MODEM_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The phone book: the numbers, and who is called with them. */
#define PHONEBOOK_FILE "phonebook.txt"
#define PHONEBOOK_MAX  100

struct phone_entry {
	char number[33];             /* its digits */
	char shown[24];              /* as the file has it */
	char name[41];
	char host[128];
	char port[6];
	int raw;                     /* no telnet: every byte as it is */
	int how;                     /* what its screens become: BBS_* (bbs_text.h) */
};

/* A line of the phone book. FALSE for a comment, an empty line or one that makes
   no sense. */
int phonebook_line(const char *line, struct phone_entry *entry);
/* Reads the N-th entry (from 0) of the file on the card. FALSE if there isn't one. */
int phonebook_entry(int n, struct phone_entry *entry);
/* Who NUMBER is: from the phone book, or an IP address dialled as twelve digits,
   and a port as five more. FALSE if nobody is. */
int phonebook_find(const char *number, struct phone_entry *entry);

struct adam_line;
/* The line that the modem is on: its calls. */
extern const struct adam_line bmadam_phone_line;

/* Once a frame: what was sent goes out, and what has come is taken in. */
void modem_poll(void);
int modem_in_use(void);
/* Ends the call there is. */
void modem_drop(void);
/* "On the hook", "Calling" or the name of who it is connected to. */
void modem_status(char *text, unsigned size);

#ifdef __cplusplus
}
#endif

#endif /* BMADAM_MODEM_H_ */
