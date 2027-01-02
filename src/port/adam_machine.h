/*
 * adam_machine.h - the emulated ADAM or ColecoVision (machine.c, on
 * adamcore), for the rest of BMAdam's front end.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_ADAM_MACHINE_H_
#define BMADAM_ADAM_MACHINE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The drives: disk drives 1-4 (AdamNet's devices 4-7) and data pack drives 1
   and 2 (device 8, and 18H on the same node). */
#define ADAM_DISK_DRIVES 4
#define ADAM_TAPE_DRIVE  ADAM_DISK_DRIVES
#define ADAM_TAPE_DRIVE_2 (ADAM_TAPE_DRIVE + 1)
#define ADAM_DRIVES      (ADAM_DISK_DRIVES + 2)

/* The hard drives on Micro Innovations' IDE card, which is there when there is
   one of them. */
#define ADAM_HARD_DRIVES 2

/* The picture adamcore makes: 256x192 with 10 lines of border above and
   below. */
#define ADAM_PICTURE_W 256
#define ADAM_PICTURE_H 212

/* Whom Coleco's ADAMLink modem calls: adamcore's adamcore_modem_ops (modem.c). */
struct adam_line {
	void (*dial)(void *ud, const char *number);
	void (*hang_up)(void *ud);
	int (*carrier)(void *ud);
	void (*send)(void *ud, uint8_t byte);
	int (*receive)(void *ud);
};

struct adam_settings {
	int colecovision;       /* a ColecoVision (no ADAM: the cartridge starts) */
	int sgm;                /* the ColecoVision has a Super Game Module */
	int memory_expander;    /* the ADAM's, in K: 64 to 2048 */
	int palette;            /* adamcore's: 0-3 */
	unsigned sound_rate;    /* the sound's rate, 0 for none */
	const uint8_t *os7;     /* the ROMs: 8K ColecoVision BIOS */
	const uint8_t *eos;     /* 8K EOS (an ADAM) */
	const uint8_t *writer;  /* 32K SmartWriter (an ADAM) */
	int fujinet_port;       /* FujiNet-PC connects here (Bus over IP); 0 off */
	/* The printer: gets what the ADAM prints. NULL for none; with a
	   fujinet_port the printer is FujiNet's. */
	void (*printer)(void *ud, const uint8_t *data, int n);
	/* The same for a parallel printer card, which FujiNet has nothing to do with. */
	void (*printer_card)(void *ud, const uint8_t *data, int n);
	int clock;              /* the ADAM has Eve's clock card */
	int synthesizer;        /* it has the ADAM Speech Synthesizer; a ColecoVision too */
	const uint8_t *speech;  /* the 2K ROM of both cards' speech chip, or NULL */
	int f18a;               /* an F18A in the TMS9928A's place */
	int columns80;          /* the ADAM's 80-column unit: COLUMNS80_* */
	int speech_volume;      /* both cards' speech, in per cent: 100 as it was made */
	const struct adam_line *modem;  /* the ADAM has the modem, on this line; or NULL */
	int modem_speed;        /* in bits a second: it was 300 */
};

/* Builds the machine (with the cartridge and the media there were) and
   switches it on. Returns 0, or -1. Starting again replaces the machine
   there was. */
int adam_start(const struct adam_settings *settings);
/* Takes the printer away (NULL), or connects one, while the machine runs. */
void adam_set_printer(void (*printer)(void *ud, const uint8_t *data, int n));
void adam_set_printer_card(void (*printer)(void *ud, const uint8_t *data, int n));
/* Puts Eve's clock card in, or takes it out, while the machine runs. */
void adam_set_clock(int on);
/* The same for the ADAM Speech Synthesizer. */
void adam_set_synthesizer(int on);
void adam_set_speech_volume(int percent);
/* Puts Coleco's modem in with its line, or takes it out (NULL), hanging up; and how fast
   it is, which can change during a call. */
void adam_set_modem(const struct adam_line *line);
void adam_set_modem_speed(int bps);
/* An 80-column unit: a terminal (h19.c) with a serial port at 54H
   (Orphanware's) or 4CH (Eve's VD-MB). Connects one, switched on, while the
   machine runs. */
#define COLUMNS80_NONE       0
#define COLUMNS80_ORPHANWARE 1
#define COLUMNS80_EVE        2
void adam_set_columns80(int unit);
/* Whether the display is the unit's and not the ADAM's own. It becomes that when
   a program first sends it something, the ADAM's again after a reset, and as
   Eve's unit is told; or as this sets it. */
int adam_showing_columns80(void);
void adam_show_columns80(int on);
int adam_running(void);
/* What it was started with, and changed to since. */
const struct adam_settings *adam_settings_now(void);
int adam_is_colecovision(void);
/* An ADAM after its game reset: running the cartridge, as a ColecoVision. */
int adam_game_mode(void);

/* Runs a frame (a 59.92 Hz NTSC frame). */
void adam_run_frame(void);
double adam_frame_rate(void);
unsigned adam_frames(void);
/* The machine has an F18A, whose picture is f18a_picture() and not adam_picture(). */
int adam_has_f18a(void);
/* The last frame's picture, RGB565, ADAM_PICTURE_W x ADAM_PICTURE_H. */
const uint16_t *adam_picture(void);
void adam_set_palette(int palette);

/* N mono samples of sound, at the rate adam_start() was given. */
void adam_sound(int16_t *samples, int n);

/* The reset switches: the computer's (EOS starts SmartWriter, or what is
   in a drive) or the game's (the cartridge starts). As switching the
   machine off and on, with POWER. */
void adam_reset(int game, int power);

/* A cartridge (.col, .rom, .bin) in the slot, or NULL to take it out.
   Returns 0, or -1 if it can't be read. The machine isn't reset. */
int adam_cartridge_insert(const char *path);
const char *adam_cartridge_path(void);
/* Saves what a game has written to its cartridge, if it has (supercart.h). */
int adam_cartridge_save(int now);

/* The ADAM's expansion ROM (.rom, .bin: up to 32K, beginning with 66H 99H, by which the
   ADAM knows one), or NULL to take it out. Returns 0, or -1 if it can't be read
   or isn't one. The machine isn't reset. A ColecoVision has no place for it. */
int adam_expansion_rom_insert(const char *path);
const char *adam_expansion_rom_path(void);

/* A disk image (.dsk) in drive N (0-3), or a data pack (.ddp) in
   ADAM_TAPE_DRIVE or ADAM_TAPE_DRIVE_2; NULL takes it out. Returns 0, or -1. */
int adam_media_insert(int drive, const char *path);
const char *adam_media_path(int drive);
/* A hard drive's image (.hdd, .img: its sectors, one after another) as hard
   drive N (0 or 1), or NULL to take it away. Returns 0, or -1. For before
   adam_start(), or a power cycle: programs only look for one when they
   start. */
int adam_hard_drive_insert(int n, const char *path);
const char *adam_hard_drive_path(int n);
/* Whether a drive was used in the last fraction of a second. */
int adam_media_active(void);
/* Pushes what was written to the media out to the card. */
void adam_media_flush(void);
/* A FujiNet (FujiNet-PC) is connected. */
int adam_fujinet_connected(void);

/* ---- Cheats (cheats.c) ---- */

/* The byte at a Z80 address of the memory that what runs keeps things in, or -1 if it
   has none there. A cartridge's is the ColecoVision's 1K, or the Super Game Module's;
   an ADAM program's is the ADAM's own 64K, whatever is switched in. */
int adam_memory(unsigned address);
void adam_set_memory(unsigned address, uint8_t value);
/* How many times the machine has been switched on or reset: it changes with each. */
unsigned adam_starts(void);

/* ---- Snapshots (snapshots.c) ---- */

struct snapshot_io;
/* The machine's state: of the snapshot of a machine with the same settings. */
void adam_state(struct snapshot_io *io);
/* A check sum (CRC-32) of the cartridge, and of what is in a drive, as it is now; 0
   without one, or if it can't be read. */
uint32_t adam_cartridge_sum(void);
uint32_t adam_expansion_rom_sum(void);
uint32_t adam_media_sum(int drive);

/* A key on the ADAM's keyboard: its code (the ADAM Technical Reference
   Manual's keyboard table). */
void adam_key(uint8_t code);
/* Hand controller N (0 or 1): HAND_* bits and the keypad's key (0-9, 10
   for '*', 11 for '#', -1 for none). */
#define HAND_UP     0x01
#define HAND_RIGHT  0x02
#define HAND_DOWN   0x04
#define HAND_LEFT   0x08
#define HAND_FIRE_L 0x10
#define HAND_FIRE_R 0x20
#define HAND_FIRE_3 0x40      /* a Super Action Controller's other two */
#define HAND_FIRE_4 0x80
void adam_controller(int n, int bits, int keypad);
/* How many of adam_key()'s keys the program has read, all told: it changes
   when one is. */
unsigned adam_keys_read(void);
/* Turns the spinner on hand controller N's port (a steering wheel, a speed
   roller, one direction of the roller controller) by STEPS, either way. */
void adam_spinner(int n, int steps);

/* The text on the screen (the VDP's name table read as characters), a
   line each row, for the PC simulator's tests. */
void adam_screen_text(char *out, unsigned size);

#ifdef __cplusplus
}
#endif

#endif /* BMADAM_ADAM_MACHINE_H_ */
