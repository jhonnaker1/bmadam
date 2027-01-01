/*
 * modem.c - the far end of Coleco's ADAMLink modem: calls over the network.
 *
 * adamcore has the modem (its adamlink.c) and tells the number a program dials.
 * Whom that is is in phonebook.txt on the card, a line for each:
 *
 *   555-1234  bbs.example.com:23  The Example BBS
 *
 * (the port is 23 without one; /raw after it switches telnet off, and /text and
 * /ansi change what the board draws: see bbs_text.c). The call is
 * made in the background, as a server that doesn't answer takes long to say so,
 * while the program waits for its carrier. Whatever is said of a call shows as a
 * notice.
 *
 * Bulletin boards on the internet speak telnet (RFC 854), which a terminal program
 * of the ADAM's knows nothing of. So it is done here, once the far end shows that it
 * does: its commands are taken out and answered (it echoes, no line mode, 8 bits, a
 * plain terminal; the rest is refused), and a 255 and a Return are sent as telnet
 * has them.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../host.h"
#include "adam_machine.h"
#include "bbs_text.h"
#include "bmadam.h"
#include "modem.h"
#include "osd.h"

#if defined(BMADAM_HOST_LIBC) && !defined(BMADAM_DESKTOP)     /* as in machine.c */
FILE *__wrap_fopen(const char *path, const char *mode);
#define fopen __wrap_fopen
#endif

/* ---- The phone book -------------------------------------------------------------- */

int phonebook_line(const char *line, struct phone_entry *e)
{
	char number[64], address[160];
	int at = 0, i, n = 0;
	char *port, *slash, *next;
	memset(e, 0, sizeof *e);
	while (isspace((unsigned char) *line))
		line++;
	if (*line == '#' || sscanf(line, "%63s %159s%n", number, address, &at) != 2)
		return FALSE;
	for (i = 0; number[i] != '\0'; i++) {
		if (isdigit((unsigned char) number[i])) {
			if (n < (int) sizeof e->number - 1)
				e->number[n++] = number[i];
		} else if (strchr("-().,/", number[i]) == NULL) {
			return FALSE;
		}
	}
	if (n == 0)
		return FALSE;
	snprintf(e->shown, sizeof e->shown, "%.23s", number);
	slash = strchr(address, '/');
	if (slash != NULL)
		*slash++ = '\0';
	for (; slash != NULL; slash = next) {
		next = strchr(slash, '/');
		if (next != NULL)
			*next++ = '\0';
		if (strcmp(slash, "raw") == 0)
			e->raw = TRUE;
		else if (strcmp(slash, "text") == 0)
			e->how = BBS_TEXT;
		else if (strcmp(slash, "ansi") == 0)
			e->how = BBS_ANSI;
		else
			return FALSE;
	}
	port = strchr(address, ':');
	if (port != NULL)
		*port++ = '\0';
	else
		port = "23";
	if (address[0] == '\0' || strlen(address) >= sizeof e->host || atoi(port) < 1
	    || atoi(port) > 65535)
		return FALSE;
	snprintf(e->host, sizeof e->host, "%s", address);
	snprintf(e->port, sizeof e->port, "%u", (unsigned) (uint16_t) atoi(port));
	line += at;
	while (isspace((unsigned char) *line))
		line++;
	snprintf(e->name, sizeof e->name, "%.40s", *line != '\0' ? line : address);
	for (n = (int) strlen(e->name); n > 0 && isspace((unsigned char) e->name[n - 1]); n--)
		e->name[n - 1] = '\0';
	return TRUE;
}

/* The N-th entry, or with a NUMBER the one that has it. */
static int look_up(int n, const char *number, struct phone_entry *e)
{
	char path[256], line[256];
	int found = FALSE;
	FILE *f;
	bmadam_card_path(path, sizeof path, "", PHONEBOOK_FILE);
	f = fopen(path, "r");
	if (f == NULL)
		return FALSE;
	while (!found && fgets(line, sizeof line, f) != NULL)
		if (phonebook_line(line, e))
			found = number != NULL ? strcmp(e->number, number) == 0 : n-- == 0;
	fclose(f);
	return found;
}

int phonebook_entry(int n, struct phone_entry *e)
{
	return look_up(n, NULL, e);
}

int phonebook_find(const char *number, struct phone_entry *e)
{
	size_t len = strlen(number);
	int part[4], i, port = 23;
	if (look_up(0, number, e))
		return TRUE;
	if (len != 12 && len != 17)
		return FALSE;
	for (i = 0; i < 4; i++) {
		char three[4] = "";
		memcpy(three, number + 3 * i, 3);
		part[i] = atoi(three);
		if (part[i] > 255)
			return FALSE;
	}
	if (len == 17)
		port = atoi(number + 12);
	if (port < 1 || port > 65535)
		return FALSE;
	memset(e, 0, sizeof *e);
	snprintf(e->host, sizeof e->host, "%d.%d.%d.%d", part[0], part[1], part[2], part[3]);
	snprintf(e->port, sizeof e->port, "%d", port);
	snprintf(e->number, sizeof e->number, "%s", number);
	snprintf(e->name, sizeof e->name, "%.40s", e->host);
	return TRUE;
}

/* ---- The call -------------------------------------------------------------------- */

/* A call being made in the background. Whichever of the two is done with it last,
   the task that makes it or the line, frees it. */
enum { CALL_WAITING, CALL_DONE, CALL_DROPPED };
struct call {
	int state;                   /* CALL_*, changed as one */
	int connection;              /* host_tcp_connect()'s answer */
	char host[128], port[6];
};

static struct phone_entry who;
static struct call *calling;
static int connection = -1;

#define TAKEN 512                    /* bytes from the far end at once */
static uint8_t in[8 * TAKEN + 2 * BBS_TEXT_MAX];    /* for the ADAM, telnet's part taken out */
static unsigned in_pos, in_length;
static int ended;                    /* the far end has gone: what is in IN is the last */
static uint8_t out[512];
static unsigned out_length;

/* ---- Telnet ---- */

enum { IAC = 255, DONT = 254, DO = 253, WONT = 252, WILL = 251, SB = 250, SE = 240 };
enum { T_BINARY = 0, T_ECHO = 1, T_AHEAD = 3, T_TYPE = 24, T_SIZE = 31 };

static struct {
	int on;                      /* the far end speaks it */
	int state;                   /* 0, or the byte that is gone on from */
	int option, sent_type;       /* a subnegotiation's */
	int after_return;
	int binary_in, binary_out;
	uint8_t theirs[32], ours[32];  /* options answered, a bit each */
} telnet;

static void put_out(uint8_t c)
{
	if (out_length < sizeof out)
		out[out_length++] = c;
}

static void answer(uint8_t verb, uint8_t option)
{
	put_out(IAC);
	put_out(verb);
	put_out(option);
}

/* WILL, WONT, DO or DONT. Each option is agreed to or refused once, so that the two
   ends can't go on for ever. */
static void negotiate(uint8_t verb, uint8_t option)
{
	uint8_t *seen = verb == WILL || verb == WONT ? telnet.theirs : telnet.ours;
	uint8_t bit = (uint8_t) (1 << (option & 7));
	int first = !(seen[option >> 3] & bit), yes;
	if (verb == WONT || verb == DONT) {
		if (option == T_BINARY && verb == WONT)
			telnet.binary_in = FALSE;
		if (option == T_BINARY && verb == DONT)
			telnet.binary_out = FALSE;
		return;
	}
	seen[option >> 3] |= bit;
	if (verb == WILL) {
		yes = option == T_BINARY || option == T_ECHO || option == T_AHEAD;
		telnet.binary_in |= option == T_BINARY;
		if (first)
			answer(yes ? DO : DONT, option);
	} else {
		yes = option == T_BINARY || option == T_AHEAD || option == T_TYPE
		      || (option == T_SIZE && who.how == BBS_ANSI);
		telnet.binary_out |= option == T_BINARY;
		if (first)
			answer(yes ? WILL : WONT, option);
		if (first && yes && option == T_SIZE) {
			static const uint8_t size[] = {IAC, SB, T_SIZE, 0, 80, 0, 24, IAC, SE};
			unsigned i;
			for (i = 0; i < sizeof size; i++)
				put_out(size[i]);
		}
	}
}

/* A byte from the far end: TRUE if it is for the ADAM. */
static int telnet_byte(uint8_t c)
{
	const char *type = who.how == BBS_ANSI ? "ANSI" : "DUMB";
	unsigned i;
	switch (telnet.state) {
	case 0:
		if (c == IAC) {
			telnet.state = IAC;
			return FALSE;
		}
		if (telnet.after_return && c == 0) {
			telnet.after_return = FALSE;
			return FALSE;
		}
		telnet.after_return = telnet.on && !telnet.binary_in && c == '\r';
		return TRUE;
	case IAC:
		if (c == IAC) {
			telnet.state = 0;
			return TRUE;
		}
		telnet.on = TRUE;
		telnet.state = c >= SB && c <= DONT ? c : 0;
		return FALSE;
	case SB:
		telnet.option = c;
		telnet.sent_type = FALSE;
		telnet.state = SB + 1000;
		return FALSE;
	case SB + 1000:                      /* in it */
		if (c == IAC)
			telnet.state = SB + 1001;
		else if (telnet.option == T_TYPE && c == 1)
			telnet.sent_type = TRUE;
		return FALSE;
	case SB + 1001:                      /* an IAC in it */
		telnet.state = c == SE ? 0 : SB + 1000;
		if (c == SE && telnet.sent_type) {
			put_out(IAC);
			put_out(SB);
			put_out(T_TYPE);
			put_out(0);
			for (i = 0; type[i] != '\0'; i++)
				put_out((uint8_t) type[i]);
			put_out(IAC);
			put_out(SE);
		}
		return FALSE;
	default:
		negotiate((uint8_t) telnet.state, c);
		telnet.state = 0;
		return FALSE;
	}
}

/* ---- */

static void notice(const char *what, const char *whom)
{
	char text[80];
	snprintf(text, sizeof text, what, whom);
	printf("Modem: %s\n", text);
	osd_notify(text);
}

static void call_task(void *arg)
{
	struct call *call = arg;
	int waiting = CALL_WAITING;
	call->connection = host_tcp_connect(call->host, call->port);
	if (__atomic_compare_exchange_n(&call->state, &waiting, CALL_DONE, FALSE,
	                                __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
		return;
	if (call->connection >= 0)
		host_tcp_close(call->connection);
	free(call);
}

static void hang_up(void *ud)
{
	(void) ud;
	if (calling != NULL) {
		if (__atomic_exchange_n(&calling->state, CALL_DROPPED, __ATOMIC_ACQ_REL)
		    == CALL_DONE) {
			if (calling->connection >= 0)
				host_tcp_close(calling->connection);
			free(calling);
		}
		calling = NULL;
	}
	if (connection >= 0) {
		host_tcp_close(connection);
		if (!ended)
			printf("Modem: hung up\n");
	}
	connection = -1;
	ended = FALSE;
	in_pos = in_length = out_length = 0;
}

static void dial(void *ud, const char *number)
{
	char address[20];
	hang_up(ud);
	if (!phonebook_find(number, &who)) {
		notice("%s isn't in " PHONEBOOK_FILE, number);
		return;
	}
	if (!host_network_address(address, sizeof address)) {
		notice("No network for the modem%s", "");
		return;
	}
	calling = calloc(1, sizeof *calling);
	if (calling == NULL)
		return;
	snprintf(calling->host, sizeof calling->host, "%s", who.host);
	snprintf(calling->port, sizeof calling->port, "%s", who.port);
	if (!host_run_in_background(call_task, calling)) {
		free(calling);
		calling = NULL;
		return;
	}
	notice("Calling %s", who.name);
}

/* The call that was being made: there, or not. */
static void answered(void)
{
	struct call *call = calling;
	if (call == NULL || __atomic_load_n(&call->state, __ATOMIC_ACQUIRE) != CALL_DONE)
		return;
	calling = NULL;
	connection = call->connection;
	free(call);
	if (connection < 0) {
		notice(connection == -2 ? "%s can't be found" : "%s doesn't answer", who.name);
		connection = -1;
		return;
	}
	memset(&telnet, 0, sizeof telnet);
	bbs_text_start(who.how);
	ended = FALSE;
	in_pos = in_length = out_length = 0;
	notice("Connected: %s", who.name);
}

static void flush(void)
{
	int sent;
	if (out_length == 0 || ended)
		return;
	sent = host_tcp_send(connection, out, out_length);
	if (sent > 0) {
		memmove(out, out + sent, out_length - (unsigned) sent);
		out_length -= (unsigned) sent;
	} else if (sent < 0) {
		ended = TRUE;
	}
}

static void take_in(void)
{
	uint8_t bytes[TAKEN];
	const char *asked;
	int got, i;
	/* Answers need room as well. */
	if (ended || in_pos < in_length || out_length > sizeof out / 2)
		return;
	got = host_tcp_recv(connection, bytes, sizeof bytes);
	if (got < 0) {
		ended = TRUE;
		return;
	}
	in_pos = in_length = 0;
	for (i = 0; i < got; i++)
		if ((who.raw || telnet_byte(bytes[i])) && in_length + 2 * BBS_TEXT_MAX <= sizeof in)
			in_length += bbs_text(bytes[i], in + in_length);
	in_length += bbs_text_pause(in + in_length);
	asked = bbs_text_answer();
	while (asked != NULL && *asked != '\0')
		put_out((uint8_t) *asked++);
}

void modem_poll(void)
{
	answered();
	if (connection < 0)
		return;
	take_in();
	flush();
	if (ended && in_pos >= in_length) {
		notice("%s has hung up", who.name);
		host_tcp_close(connection);
		connection = -1;
	}
}

static int carrier(void *ud)
{
	(void) ud;
	return connection >= 0;
}

static void send(void *ud, uint8_t c)
{
	(void) ud;
	if (connection < 0)
		return;
	put_out(c);
	if (telnet.on && c == IAC)
		put_out(IAC);
	else if (telnet.on && !telnet.binary_out && c == '\r')
		put_out(0);
}

static int receive(void *ud)
{
	(void) ud;
	if (connection < 0)
		return -1;
	if (in_pos >= in_length)
		take_in();
	return in_pos < in_length ? in[in_pos++] : -1;
}

const struct adam_line bmadam_phone_line = {dial, hang_up, carrier, send, receive};

int modem_in_use(void)
{
	return connection >= 0 || calling != NULL;
}

void modem_drop(void)
{
	hang_up(NULL);
}

void modem_status(char *text, unsigned size)
{
	if (connection >= 0)
		snprintf(text, size, "%s", who.name);
	else
		snprintf(text, size, "%s", calling != NULL ? "Calling" : "On the hook");
}
