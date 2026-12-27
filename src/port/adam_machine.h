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

/* The picture adamcore makes: 256x192 with 10 lines of border above and
   below. */
#define ADAM_PICTURE_W 256
#define ADAM_PICTURE_H 212

struct adam_settings {
	int colecovision;       /* a ColecoVision (no ADAM: the cartridge starts) */
	int sgm;                /* the ColecoVision has a Super Game Module */
	int palette;            /* adamcore's: 0-3 */
	unsigned sound_rate;    /* the sound's rate, 0 for none */
	const uint8_t *os7;     /* the ROMs: 8K ColecoVision BIOS */
	const uint8_t *eos;     /* 8K EOS (an ADAM) */
	const uint8_t *writer;  /* 32K SmartWriter (an ADAM) */
	int fujinet_port;       /* FujiNet-PC connects here (Bus over IP); 0 off */
	/* The printer: gets what the ADAM prints. NULL for none; with a
	   fujinet_port the printer is FujiNet's. */
	void (*printer)(void *ud, const uint8_t *data, int n);
};

/* Builds the machine (with the cartridge and the media there were) and
   switches it on. Returns 0, or -1. Starting again replaces the machine
   there was. */
int adam_start(const struct adam_settings *settings);
/* Takes the printer away (NULL), or connects one, while the machine runs. */
void adam_set_printer(void (*printer)(void *ud, const uint8_t *data, int n));
int adam_running(void);
int adam_is_colecovision(void);
/* An ADAM after its game reset: running the cartridge, as a ColecoVision. */
int adam_game_mode(void);

/* Runs a frame (a 59.92 Hz NTSC frame). */
void adam_run_frame(void);
double adam_frame_rate(void);
unsigned adam_frames(void);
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

/* A disk image (.dsk) in drive N (0-3), or a data pack (.ddp) in
   ADAM_TAPE_DRIVE or ADAM_TAPE_DRIVE_2; NULL takes it out. Returns 0, or -1. */
int adam_media_insert(int drive, const char *path);
const char *adam_media_path(int drive);
/* Whether a drive was used in the last fraction of a second. */
int adam_media_active(void);
/* Pushes what was written to the media out to the card. */
void adam_media_flush(void);
/* A FujiNet (FujiNet-PC) is connected. */
int adam_fujinet_connected(void);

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
