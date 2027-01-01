/*
 * bmadam.h - shared declarations for BMAdam's front end to adamcore.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_PORT_H_
#define BMADAM_PORT_H_

#include <stddef.h>
#include <stdint.h>

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* USB HID usage codes (keyboard page) that BMAdam itself uses. */
enum {
	USAGE_A = 0x04, USAGE_X = 0x1b, USAGE_Z = 0x1d, USAGE_1 = 0x1e, USAGE_0 = 0x27,
	USAGE_RETURN = 0x28, USAGE_ESCAPE = 0x29, USAGE_BACKSPACE = 0x2a,
	USAGE_TAB = 0x2b, USAGE_SPACE = 0x2c, USAGE_MINUS = 0x2d, USAGE_EQUALS = 0x2e,
	USAGE_CAPS_LOCK = 0x39,
	USAGE_F1 = 0x3a, USAGE_F4 = 0x3d, USAGE_F6 = 0x3f, USAGE_F7 = 0x40, USAGE_F8 = 0x41,
	USAGE_F9 = 0x42, USAGE_F10 = 0x43, USAGE_F11 = 0x44, USAGE_F12 = 0x45,
	USAGE_PAUSE = 0x48, USAGE_INSERT = 0x49, USAGE_HOME = 0x4a, USAGE_PAGEUP = 0x4b,
	USAGE_DELETE = 0x4c, USAGE_END = 0x4d, USAGE_PAGEDOWN = 0x4e,
	USAGE_RIGHT = 0x4f, USAGE_LEFT = 0x50, USAGE_DOWN = 0x51, USAGE_UP = 0x52,
	USAGE_KP_DIVIDE = 0x54, USAGE_KP_MULTIPLY = 0x55, USAGE_KP_MINUS = 0x56,
	USAGE_KP_PLUS = 0x57, USAGE_KP_ENTER = 0x58, USAGE_KP_1 = 0x59, USAGE_KP_0 = 0x62,
	USAGE_KP_PERIOD = 0x63, USAGE_POWER = 0x66,
	USAGE_LCTRL = 0xe0, USAGE_LSHIFT = 0xe1, USAGE_LALT = 0xe2, USAGE_LGUI = 0xe3,
	USAGE_RCTRL = 0xe4, USAGE_RSHIFT = 0xe5, USAGE_RALT = 0xe6, USAGE_RGUI = 0xe7
};

/* F12 opens the menu (as in the other BM emulators), and with Shift takes a
   screen capture. F1 to F10 are the ADAM's own keys (keymap.c), F11 switches
   the keyboard between the ADAM's keyboard and hand controller 1. */
#define KEY_MENU   USAGE_F12
#define KEY_SWITCH USAGE_F11

/* ---- platform.c --------------------------------------------------------- */

void bmadam_main(void);
const char *bmadam_sd_root(void);
/* PATH in the card's DIR folder ("" for the root). */
void bmadam_card_path(char *path, unsigned size, const char *dir, const char *name);
/* The frame buffer shown on the display (RGB565), for the on-screen
   display. */
uint16_t *bmadam_framebuffer(int *pitch_px);
/* Shows the on-screen display's 640x460 area (TRUE) or the emulator's
   picture (FALSE). */
void bmadam_osd_view(int on);
/* Called while a menu waits: keeps sound fed and runs network requests. */
void bmadam_idle(void);
double bmadam_refresh_rate(void);
int bmadam_vsync_locked(void);
void bmadam_video_settings_changed(void);
/* The display's resolution setting changed (the Pi 5). */
void bmadam_display_mode_changed(void);
/* Reboot or power off, closing files first. */
void bmadam_request_power(int power_off);
/* Web UI requests waiting to be done; menus close for them. */
int bmadam_pending_requests(void);
/* The machine emulated: "Coleco ADAM". */
const char *bmadam_machine_text(void);
const char *bmadam_machine_name(int colecovision);
/* How fast the emulation runs, in percent of the real machine's speed,
   over the last second or so. */
int bmadam_speed_percent(void);
/* The disk activity line (disk_activity): on or off. */
int bmadam_disk_activity(void);
void bmadam_set_disk_activity(int on);

/* The machine's settings (in bmadam.cfg) changed: ADAM or ColecoVision,
   the Super Game Module. It is built again and starts afresh. */
void bmadam_restart_machine(void);
/* The printer= or printer_card= setting changed. */
void bmadam_printer_changed(void);
/* Another profile runs (profiles.c): the machine is built again from its
   settings, with its cartridge and media. */
void bmadam_profile_changed(void);
/* The updater (src/update/) takes the screen, all 640x480 of it, or gives it
   back. */
void bmadam_updating(int on);
/* Switches the machine off and on. */
void bmadam_power_cycle(void);
/* The reset switches: the computer's (the ADAM starts from its drives, or
   SmartWriter) or the game's (the cartridge starts). */
void bmadam_reset(int game);
/* ColecoVision (TRUE) or ADAM, as bmadam.cfg has it. */
int bmadam_colecovision(void);
/* The size of the ADAM's memory expander, in K (memory_expander=): the
   largest of 64, 256, 512, 1024 and 2048 that isn't more than the setting. */
int bmadam_memory_expander(void);
/* The ADAM's 80-column unit (columns80=): COLUMNS80_* (adam_machine.h), and a
   unit's value for the setting. */
int bmadam_columns80(void);
/* The video chip is an F18A (video_chip=), not the TMS9928A. */
int bmadam_f18a(void);
const char *bmadam_columns80_value(int unit);
/* The loudest speech_volume= can be, in per cent. */
#define SPEECH_VOLUME_MAX 200

/* usbsticks.c: the USB sticks as the folders USB:, USB2: and USB3: in the
   card's top folder. bmadam_usb_path() writes the stick's own path for
   one in those folders ("/USB:/x.dsk" is "USB:/x.dsk") and returns the
   stick (0-2), or -1 for a path that isn't in them;
   bmadam_usb_stick_of() is the stick a file's path is on, or -1;
   bmadam_usb_is_card_root() is whether a folder is the card's top one;
   bmadam_usb_folder(i) the folder of the i-th stick plugged in, or NULL.
   bmadam_check_usb_sticks(), once a second, takes out the media on a
   stick pulled out. */
int bmadam_usb_path(const char *path, char *out, size_t size);
int bmadam_usb_stick_of(const char *path);
int bmadam_usb_is_card_root(const char *path);
const char *bmadam_usb_folder(int i);
void bmadam_check_usb_sticks(void);
/* A cartridge in the slot, kept in bmadam.cfg; NULL takes it out. The
   machine starts it (a game reset). Returns 0, or -1 if it can't be
   read. */
int bmadam_set_cartridge(const char *path);
/* The ADAM's expansion ROM, kept in bmadam.cfg; NULL takes it out. The machine is
   switched off and on. Returns 0, or -1 if it isn't one. */
int bmadam_set_expansion_rom(const char *path);
/* A disk in drive N (0-3), or a data pack in ADAM_TAPE_DRIVE or
   ADAM_TAPE_DRIVE_2, kept in
   bmadam.cfg; NULL takes it out. Returns 0, or -1. */
int bmadam_set_media(int drive, const char *path);
/* A hard drive's image as hard drive N (0 or 1), kept in bmadam.cfg; NULL takes
   it away. The machine is switched off and on. Returns 0, or -1. */
int bmadam_set_hard_drive(int n, const char *path);
/* Settings in bmadam.cfg (the running profile's, for the machine's own). */
int bmadam_setting_on(const char *name, int default_value);
/* Whether a setting's text (NULL or "" for none) is on. */
int bmadam_text_on(const char *value, int default_value);
void bmadam_save_setting(const char *name, const char *value);

/* ---- roms.c --------------------------------------------------------------- */

/* Finds the ROMs in the card's roms folder: the ColecoVision's BIOS (OS 7)
   and the ADAM's EOS and SmartWriter, under ADAM emulators' names
   (OS7.ROM, EOS.ROM, WRITER.ROM) or MAME's (the chips' dumps). Returns
   the ones it found; NULL for one that isn't there. */
struct bmadam_roms {
	const uint8_t *os7, *eos, *writer, *speech;
};
void bmadam_roms_find(struct bmadam_roms *roms);
/* What is missing, for people ("" when nothing is). */
const char *bmadam_roms_missing(int colecovision);
#ifdef BMADAM_DESKTOP
/* Whether NAME is a ROM's (for unpacking MAME's zips), and looking for them again
   after more came. */
int bmadam_rom_known(const char *name);
void bmadam_roms_search_again(void);
#endif

/* ---- audio.c ---------------------------------------------------------------- */

/* Opens the sound output; returns the rate in use (0 for none). */
unsigned bmadam_sound_open(void);
unsigned bmadam_sound_rate(void);
void bmadam_feed_silence(void);
/* Plays the sound of the frame just run. */
void bmadam_sound_frame(void);
/* The sound volume, 0-100 (kept in bmadam.cfg). */
int bmadam_volume(void);
void bmadam_set_volume(int volume);

/* ---- screen.c ---------------------------------------------------------------- */

/* The frame buffer's size. */
/* The names and words that differ in OpenAdam, the desktop version (src/desktop),
   whose "card" is a folder. */
#ifdef BMADAM_DESKTOP
#define BMADAM_NAME "OpenAdam"
#define BMADAM_SETTINGS_FILE "openadam.cfg"
#define BMADAM_CANNOT_WRITE "Cannot write it. Is the disk full?"
#else
#define BMADAM_NAME "BMAdam"
#define BMADAM_SETTINGS_FILE "bmadam.cfg"
#define BMADAM_CANNOT_WRITE "Cannot write it to the card. Is the card full?"
#endif

#define BMADAM_FB_W 640
#define BMADAM_FB_H 500             /* the 80-column unit's picture; others are 480 or less */

/* Sets up the frame buffer: RGB565, BMADAM_FB_W x BMADAM_FB_H. */
void bmadam_screen_init(uint16_t *pixels, int pitch_px);
/* Copies the machine's last picture to the frame buffer, if it changed
   (or FORCE). Returns TRUE if it was copied. */
int bmadam_screen_copy(int force);
/* The picture's size, and the display's aspect ratio for it. */
void bmadam_screen_view(int *w, int *h, double *aspect);
/* Lines at the bottom of the picture the notification and disk light are
   drawn over: they are copied again each frame. */
void bmadam_screen_dirty_bottom(void);
/* The picture last copied, of bmadam_screen_view()'s size, with its border and
   nothing drawn over it, for screen captures: line Y, two pixels to a byte (the
   left one in the high half), as numbers 0-15, or a byte each with an F18A, whose
   picture has more colours (FALSE if there is none yet), from line 0 on, and then the
   colours those stand for: 16 or 256, which bmadam_screen_palette() returns. */
#define BMADAM_CAPTURE_W 640        /* the widest */
#define BMADAM_PICTURE_W 284
#define BMADAM_PICTURE_H 240
int bmadam_screen_line(int y, uint8_t line[BMADAM_CAPTURE_W]);
int bmadam_screen_colours(void);     /* 16 or 256 */
/* The display's size and place in the frame buffer, after the picture shown
   changed to the 80-column unit's or back (platform.c). */
void bmadam_apply_view(void);
int bmadam_screen_palette(uint8_t rgb[256][3]);
/* The colours (palette=): adamcore's. */
#define BMADAM_PALETTES 4
int bmadam_palette(void);
void bmadam_set_palette(int palette);
const char *bmadam_palette_name(int palette);
/* Reads palette= again. */
void bmadam_reload_palette(void);

/* ---- keymap.c ---------------------------------------------------------------- */

/* A key (USB HID usage) pressed or released, for the ADAM's keyboard. */
void bmadam_key(int usage, int pressed);
/* Once a frame: a held key repeats, as the ADAM's keyboard repeats it. */
void bmadam_key_repeat(void);
/* Releases every key held (before a menu opens). */
void bmadam_release_keys(void);

/* ---- input.c --------------------------------------------------------- */

/* Reads the keyboard, gamepads and GPIO joysticks into the machine, once
   a frame. Returns TRUE if the menu should open. */
int bmadam_read_input(void);
/* Where each hand controller (0 or 1) comes from. */
enum {
	JOY_NONE, JOY_PAD1, JOY_PAD2, JOY_GPIO1, JOY_GPIO2, JOY_SOURCES
};
int bmadam_joystick_source(int n);
void bmadam_set_joystick_source(int n, int source);
/* Whether hand controller N is a Super Action Controller, with four buttons. */
int bmadam_super_action(int n);
void bmadam_set_super_action(int n, int on);
const char *bmadam_joystick_source_name(int source);
/* The PC's keyboard is hand controller 1 (TRUE: the arrow keys, the fire
   buttons, the digits the keypad) or the ADAM's keyboard. F11 switches;
   a ColecoVision has no keyboard, so there it always is. */
int bmadam_keyboard_is_controller(void);
void bmadam_set_keyboard_controller(int on);
/* The USB mouse as a spinner: the wheel or roller some games steer with, on
   hand controller 1 or 2, or the roller controller, on both (left and right
   on 1's, up and down on 2's); or the steering wheel, which is on 1 and leaves
   the rest of the first hand controller to be 2. */
enum {
	MOUSE_NONE, MOUSE_WHEEL, MOUSE_SPINNER1, MOUSE_SPINNER2, MOUSE_ROLLER, MOUSE_USES
};
int bmadam_mouse_use(void);
void bmadam_set_mouse_use(int use);
const char *bmadam_mouse_use_name(int use);
/* Which way it turns, and how fast (0 slow, 1 normal, 2 fast). */
int bmadam_mouse_reverse(void);
void bmadam_set_mouse_reverse(int on);
#define MOUSE_SPEEDS 3
int bmadam_mouse_speed(void);
void bmadam_set_mouse_speed(int speed);
/* The gamepads as spinners: how far the stick is to the side is how fast the spinner
   turns; or the D-pad, on a pad without a stick. PADSPIN_OWN: each its own hand
   controller's; the others are as the mouse's. */
enum { PADSPIN_NONE, PADSPIN_WHEEL, PADSPIN_OWN, PADSPIN_ROLLER, PADSPIN_USES };
int bmadam_pad_spinner(void);
void bmadam_set_pad_spinner(int use);
const char *bmadam_pad_spinner_name(int use);
int bmadam_pad_speed(void);      /* as the mouse's */
void bmadam_set_pad_speed(int speed);
/* The machine starts again: whether what runs reads the keyboard isn't known. */
void bmadam_new_program(void);
/* Logs it when keys bounced since the last time. */
void bmadam_log_keys(void);
/* How many times a held key has been sent again (keymap.c). */
int bmadam_key_repeats(void);
/* Forgets how far the mouse has moved (while the menu was open). */
void bmadam_drop_mouse(void);
/* Reads joy1=, joy2=, super_action1=, super_action2=, keyboard_controller=, the mouse's and the
   gamepads' settings again. */
void bmadam_reload_joysticks(void);

/* ---- statusbar.c --------------------------------------------------------- */

/* Draws the disk activity line (while the machine uses a drive) over the
   picture. */
void bmadam_draw_disk_activity(uint16_t *fb, int pitch_px, int w, int h);

/* ---- menu.c ---------------------------------------------------------------- */

void bmadam_menu(void);

#ifdef __cplusplus
}
#endif

#endif /* BMADAM_PORT_H_ */
