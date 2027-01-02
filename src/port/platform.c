/*
 * platform.c - adamcore's platform layer for BMAdam.
 *
 * On top of the Circle kernel services in src/host.h: builds the ADAM (or
 * a ColecoVision) from the ROMs on the card, runs it a frame (one
 * TMS9928A retrace) at a time, copies its picture to the display and plays
 * its sound. The machine itself is machine.c (on adamcore); the keyboard
 * is keymap.c, the hand controllers input.c, the sound audio.c, the
 * picture screen.c, the menu menu.c and osd.c.
 *
 * Frames: when the display refreshes at (close to) the ADAM's rate
 * (59.92 Hz), each frame is shown on its own display refresh, so
 * scrolling is perfectly smooth; otherwise a timer keeps the pace. On the
 * Pi 4 and 5 the display is set to the ADAM's rate.
 *
 * Settings: the machine's (ADAM or ColecoVision, the cartridge, the disks
 * and data pack, the hand controllers) and BMAdam's (video, sound volume,
 * network) are kept in bmadam.cfg in the card's root; a profile has the
 * machine's of its own (profiles.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../host.h"
#include "bmadam.h"
#include "cheats.h"
#include "osd.h"
#include "modem.h"
#include "printer.h"
#include "adam_machine.h"
#include "profiles.h"
#include "../update/update.h"
#include "screen_capture.h"
#include "snapshots.h"
#include "supercart.h"
#include "web_media.h"

/* ---- Settings ---------------------------------------------------------------- */

const char *bmadam_sd_root(void)
{
	return host_option("root", "/");
}

void bmadam_card_path(char *path, unsigned size, const char *dir, const char *name)
{
	const char *root = bmadam_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s%s%s", root, len > 0 && root[len - 1] == '/' ? "" : "/",
	         dir, dir[0] ? "/" : "", name);
}

int bmadam_setting_on(const char *name, int default_value)
{
	return bmadam_text_on(bmadam_option(name, NULL), default_value);
}

int bmadam_text_on(const char *value, int default_value)
{
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "on") == 0
	    || strcmp(value, "yes") == 0 || strcmp(value, "true") == 0;
}

void bmadam_save_setting(const char *name, const char *value)
{
	if (!bmadam_option_save(name, value))
		printf("BMAdam: cannot save %s= in bmadam.cfg\n", name);
}

/* ---- Video ------------------------------------------------------------------- */

static uint16_t *fb_pixels;
static int fb_pitch_px;
static int osd_view;
static int updating;            /* the updater has the screen (src/update/) */

static double refresh_rate = 60.0;
static int vsync_lock;
static double machine_rate;     /* the ADAM's frame rate the mode was set for */

uint16_t *bmadam_framebuffer(int *pitch_px)
{
	*pitch_px = fb_pitch_px;
	return fb_pixels;
}

void bmadam_apply_view(void)
{
	int w, h;
	double aspect;
	if (updating) {
		host_video_set_view(0, 0, 640, 480, 640.0 / 480.0);
		return;
	}
	if (osd_view) {
		host_video_set_view(0, 0, 640, 460, 640.0 / 460.0);
		return;
	}
	bmadam_screen_view(&w, &h, &aspect);
	host_video_set_view(0, 0, w, h, aspect * host_option_double("aspect", 1.0));
}

void bmadam_osd_view(int on)
{
	osd_view = on;
#ifdef BMADAM_DESKTOP
	host_mouse_for_machine(!on);
#endif
	bmadam_apply_view();
	if (!on)
		bmadam_screen_copy(TRUE);
}

static void clear_framebuffer(void)
{
	int y;
	for (y = 0; y < BMADAM_FB_H; y++)
		memset(fb_pixels + y * fb_pitch_px, 0, BMADAM_FB_W * 2);
}

static double adam_rate(void)
{
	return adam_frame_rate();
}

static void measure_refresh_rate(void)
{
#ifdef BMADAM_DESKTOP
	/* timing says little in a window: the display is asked */
	double rate = host_display_rate();
	if (rate < 20.0)
		rate = 60.0;
	if (rate == refresh_rate)
		return;
	refresh_rate = rate;
#else
	enum { SKIP = 3, COUNT = 20 };
	double start = 0.0, rate;
	int i;
	for (i = 0; i < SKIP + COUNT; i++) {
		host_video_present(TRUE);
		if (i == SKIP - 1)
			start = host_time();
	}
	rate = COUNT / (host_time() - start);
	if (rate > 20.0 && rate < 250.0)
		refresh_rate = rate;
#endif
	printf("BMAdam: display refresh rate %.3f Hz\n", refresh_rate);
}

static void update_sync_mode(void)
{
	const char *mode = host_option("vsync", "auto");
	double rate = adam_rate();
	if (strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0)
		vsync_lock = FALSE;
	else if (strcmp(mode, "on") == 0 || strcmp(mode, "1") == 0)
		vsync_lock = TRUE;
	else {
		double ratio = refresh_rate / rate;
		vsync_lock = ratio > 0.98 && ratio < 1.02;
	}
	printf("BMAdam: display %.2f Hz, ADAM %.2f Hz, %s\n", refresh_rate, rate,
	       vsync_lock ? "synchronised to the display" : "timer paced");
}

/* Where the host can set the video mode (the Pi 4 and 5), the display is
   set to the ADAM's rate, and timed again, whenever that changes. */
static void match_display_rate(void)
{
	double rate = adam_rate();
#ifdef BMADAM_DESKTOP
	static double display_rate;     /* the window can go to another display */
	if (rate == machine_rate && host_display_rate() == display_rate)
		return;
	display_rate = host_display_rate();
	measure_refresh_rate();
#else
	if (rate == machine_rate)
		return;
#endif
	machine_rate = rate;
	if (host_display_match_rate(rate))
		measure_refresh_rate();
	update_sync_mode();
}

double bmadam_refresh_rate(void)
{
	return refresh_rate;
}

int bmadam_vsync_locked(void)
{
	return vsync_lock;
}

void bmadam_video_settings_changed(void)
{
	if (fb_pixels == NULL)
		return;
	update_sync_mode();
	clear_framebuffer();
	bmadam_apply_view();
	bmadam_screen_copy(TRUE);
}

void bmadam_display_mode_changed(void)
{
	machine_rate = 0.0;
	match_display_rate();
	bmadam_sound_open();
	bmadam_apply_view();
}

/* ---- Machine ------------------------------------------------------------- */

int bmadam_colecovision(void)
{
	return bmadam_setting_on("colecovision", FALSE);
}

int bmadam_memory_expander(void)
{
	int wanted = host_option_int("memory_expander", 64), k = 2048;
	while (k > wanted && k > 256)
		k /= 2;
	return k <= wanted ? k : 64;
}

int bmadam_f18a(void)
{
	return strcmp(bmadam_option("video_chip", "tms9928a"), "f18a") == 0;
}

static const char *const columns80_values[] = {"none", "orphanware", "eve"};

int bmadam_columns80(void)
{
	const char *value = bmadam_option("columns80", "none");
	int unit;
	for (unit = COLUMNS80_EVE; unit > COLUMNS80_NONE; unit--)
		if (strcmp(value, columns80_values[unit]) == 0)
			break;
	return unit;
}

const char *bmadam_columns80_value(int unit)
{
	return columns80_values[unit];
}

static int speech_volume_setting(void)
{
	int v = host_option_int("speech_volume", 100);
	return v < 0 ? 0 : v > SPEECH_VOLUME_MAX ? SPEECH_VOLUME_MAX : v;
}

static int modem_speed_setting(void)
{
	int bps = host_option_int("modem_speed", 300);
	return bps < 300 ? 300 : bps > 9600 ? 9600 : bps;
}

const char *bmadam_machine_text(void)
{
	return bmadam_machine_name(bmadam_colecovision());
}

const char *bmadam_machine_name(int colecovision)
{
	return colecovision ? "ColecoVision" : "Coleco ADAM";
}

static char error_text[160];

/* The drive's setting in bmadam.cfg: disk1 to disk4, datapack, datapack2. */
static const char *media_setting(int drive)
{
	static const char *const names[ADAM_DRIVES] = {
		"disk1", "disk2", "disk3", "disk4", "datapack", "datapack2"
	};
	return drive >= 0 && drive < ADAM_DRIVES ? names[drive] : "";
}

static const char *const hard_drive_settings[ADAM_HARD_DRIVES] = {"harddisk1", "harddisk2"};

/* The machine, as bmadam.cfg has it: an ADAM or a ColecoVision (with or
   without the Super Game Module), the cartridge and the media. */
static int start_machine(void)
{
	struct adam_settings s;
	struct bmadam_roms roms;
	const char *missing, *cart, *expansion;
	int d;
	s.colecovision = bmadam_colecovision();
	missing = bmadam_roms_missing(s.colecovision);
	if (missing[0] != '\0') {
#ifdef BMADAM_DESKTOP
		snprintf(error_text, sizeof error_text, "%s", missing);
#else
		snprintf(error_text, sizeof error_text, "%s (see roms/README.txt)", missing);
#endif
		return -1;
	}
	bmadam_roms_find(&roms);
	s.os7 = roms.os7;
	s.eos = roms.eos;
	s.writer = roms.writer;
	s.speech = roms.speech;
	s.sgm = bmadam_setting_on("sgm", TRUE);
	s.memory_expander = bmadam_memory_expander();
	/* FujiNet-PC connects to an ADAM (a ColecoVision has no AdamNet). */
	s.fujinet_port = !s.colecovision && bmadam_setting_on("fujinet", FALSE)
	                 ? host_option_int("fujinet_port", 9997) : 0;
	s.printer = bmadam_setting_on("printer", TRUE) ? bmadam_printer_data : NULL;
	s.printer_card = bmadam_setting_on("printer_card", TRUE) ? bmadam_printer_card_data : NULL;
	s.clock = bmadam_setting_on("clock", TRUE);
	s.synthesizer = bmadam_setting_on("synthesizer", TRUE);
	s.f18a = bmadam_f18a();
	s.columns80 = bmadam_columns80();
	s.speech_volume = speech_volume_setting();
	s.modem = !s.colecovision && bmadam_setting_on("modem", TRUE) ? &bmadam_phone_line : NULL;
	s.modem_speed = modem_speed_setting();
	s.palette = bmadam_palette();
	s.sound_rate = bmadam_setting_on("sound", TRUE) ? bmadam_sound_rate() : 0;
	for (d = 0; d < ADAM_DRIVES; d++) {
		const char *path = bmadam_option(media_setting(d), "");
		if (path[0] != '\0' && adam_media_path(d)[0] == '\0' && adam_media_insert(d, path) != 0)
			printf("BMAdam: %s=%s isn't there\n", media_setting(d), path);
	}
	/* A ColecoVision has no card for them. */
	for (d = 0; d < ADAM_HARD_DRIVES && !s.colecovision; d++) {
		const char *path = bmadam_option(hard_drive_settings[d], "");
		if (path[0] != '\0' && adam_hard_drive_path(d)[0] == '\0'
		    && adam_hard_drive_insert(d, path) != 0)
			printf("BMAdam: %s=%s can't be used\n", hard_drive_settings[d], path);
	}
	expansion = bmadam_option("expansion_rom", "");
	if (!s.colecovision && expansion[0] != '\0' && adam_expansion_rom_path()[0] == '\0'
	    && adam_expansion_rom_insert(expansion) != 0)
		printf("BMAdam: expansion_rom=%s can't be used\n", expansion);
	cart = bmadam_option("cartridge", "");
	if (cart[0] != '\0' && adam_cartridge_path()[0] == '\0' && adam_cartridge_insert(cart) != 0)
		printf("BMAdam: cartridge=%s can't be used\n", cart);
	if (adam_start(&s) != 0) {
		snprintf(error_text, sizeof error_text, "The ROMs in the roms folder can't be used");
		return -1;
	}
	printf("BMAdam: %s%s\n", bmadam_machine_text(),
	       s.colecovision && s.sgm ? " with the Super Game Module" : "");
	if (adam_has_f18a())
		printf("BMAdam: F18A video\n");
	if (!s.colecovision && s.columns80 != COLUMNS80_NONE)
		printf("BMAdam: %s 80-column unit\n",
		       s.columns80 == COLUMNS80_EVE ? "Eve's" : "Orphanware's");
	if (!s.colecovision && s.memory_expander > 64)
		printf("BMAdam: %dK memory expander\n", s.memory_expander);
	machine_rate = 0.0;
	match_display_rate();
	return 0;
}

static void publish_media(void);

void bmadam_restart_machine(void)
{
	bmadam_release_keys();
	bmadam_new_program();
	bmadam_printer_finish();
	if (start_machine() != 0)
		osd_message(error_text, TRUE);
}

void bmadam_printer_changed(void)
{
	bmadam_printer_finish();
	adam_set_printer(bmadam_setting_on("printer", TRUE) ? bmadam_printer_data : NULL);
	adam_set_printer_card(bmadam_setting_on("printer_card", TRUE)
	                      ? bmadam_printer_card_data : NULL);
}

/* The other profile's cartridge and media go first: start_machine() puts the
   new one's in. Closing the files saves what the machine wrote to them. */
void bmadam_profile_changed(void)
{
	int d;
	bmadam_release_keys();
	bmadam_new_program();
	bmadam_printer_finish();
	for (d = 0; d < ADAM_DRIVES; d++)
		adam_media_insert(d, NULL);
	for (d = 0; d < ADAM_HARD_DRIVES; d++)
		adam_hard_drive_insert(d, NULL);
	adam_cartridge_insert(NULL);
	adam_expansion_rom_insert(NULL);
	bmadam_reload_palette();
	if (start_machine() != 0)
		osd_notify(error_text);
	bmadam_reload_joysticks();
	publish_media();
}

void bmadam_power_cycle(void)
{
	bmadam_release_keys();
	bmadam_new_program();
	bmadam_printer_finish();
	adam_reset(FALSE, TRUE);
}

void bmadam_reset(int game)
{
	bmadam_release_keys();
	bmadam_new_program();
	bmadam_printer_finish();
	adam_reset(game, FALSE);
}

int bmadam_set_cartridge(const char *path)
{
	/* The machine is reset or switched off. */
	bmadam_printer_finish();
	if (path == NULL) {
		adam_cartridge_insert(NULL);
		bmadam_save_setting("cartridge", "");
		adam_reset(FALSE, TRUE);
		return 0;
	}
	if (adam_cartridge_insert(path) != 0)
		return -1;
	bmadam_save_setting("cartridge", path);
	/* The cartridge starts: a ColecoVision from power on, an ADAM with
	   its game reset (the computer reset starts SmartWriter). */
	adam_reset(TRUE, bmadam_colecovision());
	return 0;
}

int bmadam_set_expansion_rom(const char *path)
{
	if (adam_expansion_rom_insert(path) != 0)
		return -1;
	bmadam_save_setting("expansion_rom", path != NULL ? path : "");
	bmadam_power_cycle();
	return 0;
}

int bmadam_set_media(int drive, const char *path)
{
	if (drive < 0 || drive >= ADAM_DRIVES)
		return -1;
	if (path == NULL) {
		adam_media_insert(drive, NULL);
		bmadam_save_setting(media_setting(drive), "");
		return 0;
	}
	if (adam_media_insert(drive, path) != 0)
		return -1;
	bmadam_save_setting(media_setting(drive), path);
	return 0;
}

int bmadam_set_hard_drive(int n, const char *path)
{
	if (n < 0 || n >= ADAM_HARD_DRIVES || adam_hard_drive_insert(n, path) != 0)
		return -1;
	bmadam_save_setting(hard_drive_settings[n], path != NULL ? path : "");
	bmadam_power_cycle();
	return 0;
}

/* ---- Speed --------------------------------------------------------------- */

static int speed_percent = 100;

int bmadam_speed_percent(void)
{
	return speed_percent;
}

/* The log's line about the card and USB sticks, for each 10 seconds in which
   they were used (the counts are circle_fatfs_sectorcache_patch.diff's; not
   in the PC simulator). The log's own few writes don't make a line by
   themselves, or it would never stop. From BMAtariST, through BMTRS80. */
#ifndef BMADAM_HOST_LIBC
void fatfs_disk_stats(unsigned long long stats[9]);

static void report_card(double now)
{
	static unsigned long long last[9];
	static double since;
	static int slowest_second = 1000;
	unsigned long long total[9], d[9];
	int i;
	if (speed_percent > 0 && speed_percent < slowest_second)
		slowest_second = speed_percent;
	if (now - since < 10.0)
		return;
	fatfs_disk_stats(total);
	for (i = 0; i < 9; i++) {
		d[i] = total[i] - last[i];
		last[i] = total[i];
	}
	if (d[2] != 0 || d[4] > 10)
		printf("card: %llu reads (%llu cached), %llu KB in %.2f s; "
		       "%llu writes (%llu of one sector), %llu KB in %.2f s, slowest %.0f ms; "
		       "the machine at %d%% or more\n",
		       d[0], d[1], d[2] / 2, d[3] / 1e6,
		       d[4], d[5], d[6] / 2, d[7] / 1e6, total[8] / 1e3, slowest_second);
	since = now;
	slowest_second = 1000;
}
#else
static void report_card(double now)
{
	(void) now;
}
#endif

/* ---- Disk activity -------------------------------------------------------- */

static int da_enabled = -1;

int bmadam_disk_activity(void)
{
	if (da_enabled < 0)
		da_enabled = host_option_int("disk_activity", 1) != 0;
	return da_enabled;
}

void bmadam_set_disk_activity(int on)
{
	da_enabled = on != 0;
}

/* ---- Files ---------------------------------------------------------------- */

/* What the ADAM writes goes straight to the files; the Pi can be switched
   off at any time, so everything is pushed out to the card once a
   second. */
static void sync_files(int now)
{
	if (adam_cartridge_save(now) != 0)
		osd_notify("What the game saved can't be written to the card");
	adam_media_flush();
	fflush(NULL);
#ifndef BMADAM_DESKTOP     /* a computer writes them out by itself */
	{
		int fd;
		for (fd = 3; fd < 30; fd++)
			fsync(fd);
	}
#endif
}

/* ---- Starting a file ------------------------------------------------------ */

static int has_ext(const char *path, const char *ext)
{
	const char *dot = strrchr(path, '.');
	return dot != NULL && strcasecmp(dot, ext) == 0;
}

static int is_cartridge(const char *path)
{
	return has_ext(path, ".col") || has_ext(path, ".rom") || has_ext(path, ".bin");
}

/* A file on a USB stick comes from the web UI as the stick's own path
   ("USB:/x.dsk"); it goes in as the card's folder for the stick
   ("/USB:/x.dsk", fswrap.c), as the menu has it, so bmadam.cfg names it
   the same way. */
static const char *image_path(const char *path)
{
	static char usb_path[BMADAM_MEDIA_PATH_MAX];
	if (path[0] != '/' && strncasecmp(path, "USB", 3) == 0 && strchr(path, ':') != NULL) {
		snprintf(usb_path, sizeof usb_path, "/%s", path);
		return usb_path;
	}
	return path;
}

/* The web UI's "start this file": a cartridge goes in the slot and starts;
   a disk goes in drive 1, or a data pack in data drive 1, and the ADAM
   starts from it (its computer reset). */
static void autostart(const char *path)
{
	path = image_path(path);
	printf("Web UI: starting %s\n", path);
	if (is_cartridge(path)) {
		if (bmadam_set_cartridge(path) != 0)
			osd_notify("That isn't a cartridge");
		return;
	}
	if (has_ext(path, ".dsk") || has_ext(path, ".ddp")) {
		int drive = has_ext(path, ".ddp") ? ADAM_TAPE_DRIVE : 0;
		if (bmadam_colecovision()) {
			osd_notify("A ColecoVision has no drives: choose the ADAM (F12, Machine)");
			return;
		}
		if (bmadam_set_media(drive, path) != 0) {
			osd_notify("Cannot open that disk image");
			return;
		}
		bmadam_reset(FALSE);
		osd_notify(drive == 0 ? "Starting from the disk in drive 1"
		                      : "Starting from the data pack");
		return;
	}
	printf("Web UI: %s is not a cartridge, disk or data pack\n", path);
	osd_notify("Only cartridges, disks and data packs can be started");
}

/* ---- The web UI's drives and cartridge slot ------------------------------- */

/* What is in them, for the web UI's core: copied under a lock, after each
   change it asks for and once a second. */
static char media_path[BMADAM_MEDIA_SLOTS][BMADAM_MEDIA_PATH_MAX];
static int drives_connected;
static char media_lock;
_Static_assert(BMADAM_SLOT_DATA_DRIVE == ADAM_TAPE_DRIVE
               && BMADAM_SLOT_DATA_DRIVE_2 == ADAM_TAPE_DRIVE_2 && BMADAM_SLOT_CARTRIDGE == ADAM_DRIVES,
               "web_media.h's slots");

static void lock_media(void)
{
	while (__atomic_test_and_set(&media_lock, __ATOMIC_ACQUIRE))
		;
}

static void unlock_media(void)
{
	__atomic_clear(&media_lock, __ATOMIC_RELEASE);
}

static const char *slot_path(int slot)
{
	return slot == BMADAM_SLOT_CARTRIDGE ? adam_cartridge_path() : adam_media_path(slot);
}

static void publish_media(void)
{
	int i;
	lock_media();
	for (i = 0; i < BMADAM_MEDIA_SLOTS; i++) {
		const char *path = slot_path(i);
		/* A stick's folder under the card's root: the stick's own path. */
		if (strncasecmp(path, "/USB", 4) == 0 && strchr(path, ':') != NULL)
			path++;
		snprintf(media_path[i], sizeof media_path[i], "%s", path);
	}
	drives_connected = adam_running() && !adam_is_colecovision();
	unlock_media();
}

int bmadam_media_status(int slot, char path[BMADAM_MEDIA_PATH_MAX])
{
	int connected;
	lock_media();
	strcpy(path, media_path[slot]);
	connected = drives_connected || slot == BMADAM_SLOT_CARTRIDGE;
	unlock_media();
	return connected;
}

/* PATH from the card's top folder on, which is also the current one:
   "SD:/x.dsk", "/x.dsk" and "./x.dsk" are all "x.dsk". */
static const char *path_on_card(const char *path)
{
	if (strncasecmp(path, "SD:", 3) == 0)
		path += 3;
	while (path[0] == '/' || (path[0] == '.' && path[1] == '/'))
		path++;
	return path;
}

/* Whether two names are the same file (capitals don't count in FAT). */
static int same_image(const char *a, const char *b)
{
	a = path_on_card(a);
	return *a != '\0' && strcasecmp(a, path_on_card(b)) == 0;
}

static enum bmadam_media_result change_media(int slot, const char *path)
{
	char before[ADAM_DRIVES][BMADAM_MEDIA_PATH_MAX];
	int d;
	if (path[0] == '\0') {
		printf("Web UI: taking out what is in slot %d\n", slot + 1);
		if (slot == BMADAM_SLOT_CARTRIDGE)
			bmadam_set_cartridge(NULL);
		else
			bmadam_set_media(slot, NULL);
		return BMADAM_MEDIA_DONE;
	}
	if (slot == BMADAM_SLOT_CARTRIDGE ? !is_cartridge(path)
	    : !has_ext(path, slot >= BMADAM_SLOT_DATA_DRIVE ? ".ddp" : ".dsk")) {
		printf("Web UI: %s doesn't go in there\n", path);
		return BMADAM_MEDIA_WRONG_KIND;
	}
	if (!adam_running() || (slot != BMADAM_SLOT_CARTRIDGE && adam_is_colecovision()))
		return BMADAM_MEDIA_NO_DRIVE;
	path = image_path(path);
	printf("Web UI: inserting %s in slot %d\n", path, slot + 1);
	if (slot == BMADAM_SLOT_CARTRIDGE)
		return bmadam_set_cartridge(path) == 0 ? BMADAM_MEDIA_DONE : BMADAM_MEDIA_UNREADABLE;
	/* From another drive it is moved: two drives writing to one file would
	   spoil it. */
	for (d = 0; d < ADAM_DRIVES; d++) {
		before[d][0] = '\0';
		if (d != slot && same_image(path, adam_media_path(d))) {
			snprintf(before[d], sizeof before[d], "%s", adam_media_path(d));
			bmadam_set_media(d, NULL);
		}
	}
	if (bmadam_set_media(slot, path) == 0)
		return BMADAM_MEDIA_DONE;
	printf("Web UI: cannot use %s\n", path);
	for (d = 0; d < ADAM_DRIVES; d++)
		if (before[d][0] != '\0')
			bmadam_set_media(d, before[d]);
	return BMADAM_MEDIA_UNREADABLE;
}

/* The request is made and collected on core 0 and done on the emulator's,
   as the screen captures' (screen_capture.c). */
enum {
	MEDIA_IDLE, MEDIA_CLAIMED, MEDIA_QUEUED, MEDIA_WORKING, MEDIA_FINISHED, MEDIA_ABANDONED
};
static int media_state;
static int request_slot;
static char request_path[BMADAM_MEDIA_PATH_MAX];
static enum bmadam_media_result request_result;

static int change_media_state(int from, int to)
{
	return __atomic_compare_exchange_n(&media_state, &from, to, 0,
	                                   __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

int bmadam_request_media(int slot, const char *path)
{
	if (slot < 0 || slot >= BMADAM_MEDIA_SLOTS
	    || !change_media_state(MEDIA_IDLE, MEDIA_CLAIMED))
		return FALSE;
	request_slot = slot;
	snprintf(request_path, sizeof request_path, "%s", path);
	__atomic_store_n(&media_state, MEDIA_QUEUED, __ATOMIC_RELEASE);
	return TRUE;
}

enum bmadam_media_result bmadam_media_request_result(int timeout)
{
	for (;;) {
		int state = __atomic_load_n(&media_state, __ATOMIC_ACQUIRE);
		if (state == MEDIA_FINISHED) {
			enum bmadam_media_result result = request_result;
			__atomic_store_n(&media_state, MEDIA_IDLE, __ATOMIC_RELEASE);
			return result;
		}
		if (!timeout)
			return BMADAM_MEDIA_PENDING;
		if (state == MEDIA_IDLE || state == MEDIA_ABANDONED
		    || (state == MEDIA_QUEUED && change_media_state(state, MEDIA_IDLE))
		    || (state == MEDIA_WORKING && change_media_state(state, MEDIA_ABANDONED)))
			return BMADAM_MEDIA_TIMED_OUT;
	}
}

static void do_media_request(void)
{
	if (!change_media_state(MEDIA_QUEUED, MEDIA_WORKING))
		return;
	request_result = updating ? BMADAM_MEDIA_UPDATING
	                          : change_media(request_slot, request_path);
	publish_media();
	/* Given up on meanwhile: nobody collects it. */
	if (!change_media_state(MEDIA_WORKING, MEDIA_FINISHED))
		__atomic_store_n(&media_state, MEDIA_IDLE, __ATOMIC_RELEASE);
}

/* ---- Requests from the web UI ------------------------------------------ */

static volatile int request_power = -1;   /* 0 reboot, 1 power off */
static volatile int request_coldstart = FALSE;
static char autostart_path[600];
static volatile int request_autostart = FALSE;

void bmadam_request_power(int power_off)
{
	request_power = power_off ? 1 : 0;
}

/* Called by the web UI. */
void bmadam_request_coldstart(void)
{
	request_coldstart = TRUE;
}

/* Called by the web UI ("start this file"), on core 0: the emulator takes
   it up between frames (handle_requests()). One at a time. */
void emu_autostart_interrupt(const char *path)
{
	if (request_autostart)
		return;
	snprintf(autostart_path, sizeof autostart_path, "%s", path);
	__sync_synchronize();
	request_autostart = TRUE;
}

int bmadam_pending_requests(void)
{
	return request_power >= 0 || request_coldstart || request_autostart
	       || __atomic_load_n(&media_state, __ATOMIC_ACQUIRE) == MEDIA_QUEUED
	       || bmadam_profile_request_pending();
}

static void power(int off)
{
	printf("%s\n", off ? "Shutting down" : "Rebooting");
	bmadam_printer_finish();
	sync_files(TRUE);
	host_tcp_close_all();
	if (off)
		host_power_off();
	else
		host_reboot();
}

static void handle_requests(void)
{
	bmadam_do_captures();
	bmadam_do_snapshot();
	do_media_request();
	bmadam_do_profile_request(PROFILES_PLAYING);
	if (request_autostart) {
		__sync_synchronize();
		autostart(autostart_path);
		request_autostart = FALSE;
	}
	if (request_coldstart) {
		request_coldstart = FALSE;
		printf("Web UI: restart\n");
		bmadam_power_cycle();
	}
	if (request_power >= 0) {
		int off = request_power;
		request_power = -1;
		power(off);
	}
}

/* The updater takes the screen, before the machine starts, or gives it back. */
void bmadam_updating(int on)
{
	updating = on;
	clear_framebuffer();
	bmadam_apply_view();
}

static double last_sync_time;

void bmadam_idle(void)
{
	double now = host_time();
	if (updating) {
		bmadam_refuse_captures();
		do_media_request();
		bmadam_do_profile_request(PROFILES_UPDATING);
		if (request_power >= 0)
			power(request_power);
		return;
	}
	bmadam_feed_silence();
	if (now - last_sync_time >= 1.0) {
		last_sync_time = now;
		sync_files(FALSE);
		bmadam_check_usb_sticks();
		publish_media();
	}
	/* The picture is still there under a menu, which needn't close. */
	bmadam_do_captures();
	bmadam_do_profile_request(PROFILES_IN_MENU);
	if (request_power >= 0)
		handle_requests();
}

/* ---- Starting ----------------------------------------------------------- */

static void show_network_address(void)
{
	static int shown;
	char address[32];
	if (shown || !bmadam_setting_on("webui", TRUE))
		return;
	if (host_network_address(address, sizeof(address))) {
		char text[96];
		if (!bmadam_colecovision() && bmadam_setting_on("fujinet", FALSE))
			/* Where FujiNet-PC connects ([BOIP] host= and port=). */
			snprintf(text, sizeof(text), "FujiNet: %s:%d", address,
			         host_option_int("fujinet_port", 9997));
		else
			snprintf(text, sizeof(text), "Web UI: http://%s/", address);
		printf("BMAdam: %s\n", text);
		osd_notify(text);
		shown = TRUE;
	}
}

/* FujiNet-PC connecting or going away, once a second: said on screen. */
static void check_fujinet(void)
{
	static int was;
	int now = adam_fujinet_connected();
	if (now == was)
		return;
	was = now;
	printf("BMAdam: FujiNet %s\n", now ? "connected" : "disconnected");
	osd_notify(now ? "FujiNet connected" : "FujiNet disconnected");
}

/* The machine can't start: says why. The menu (F12) still works, and the web
   UI, to copy the ROMs to the card. */
static void stopped(const char *why)
{
	char text[320];
#ifdef BMADAM_DESKTOP
	snprintf(text, sizeof text, "%s.\n\nQuit " BMADAM_NAME " and start it again to choose "
	         "the ROM files. F12 opens the menu.", why);
#else
	snprintf(text, sizeof text, "%s.\n\nCopy the ROM files to the card (with the web UI, or "
	         "in a computer), then reboot. F12 opens the menu.", why);
#endif
	printf("BMAdam: %s\n", why);
	for (;;) {
		osd_open();
		osd_message(text, FALSE);
		while (!bmadam_read_input()) {
			bmadam_idle();
			handle_requests();
			host_video_present(TRUE);
			if (adam_running()) {   /* another profile's can */
				osd_close();
				return;
			}
		}
		osd_close();
		bmadam_menu();
		if (adam_running())
			return;
	}
}

void bmadam_main(void)
{
	int pitch;
	double last_second, frame_due = 0.0;
	unsigned frames_at_second;

	if (host_video_init(BMADAM_FB_W, BMADAM_FB_H, &fb_pixels, &pitch) != 0) {
		printf("BMAdam: no display\n");
		for (;;)
			host_sleep_us(1000000);
	}
	fb_pitch_px = pitch / 2;
	bmadam_profiles_start();
	{
		char folder[256];
		bmadam_card_path(folder, sizeof folder, "", "saves");
		supercart_folder(folder);
	}
	clear_framebuffer();
	bmadam_screen_init(fb_pixels, fb_pitch_px);
	bmadam_apply_view();
	host_display_match_rate(adam_rate());
	measure_refresh_rate();

	bmadam_sound_open();
	/* An update waiting on the card shows its screen before the machine starts,
	   and reboots if it is installed. */
	update_run_if_pending();
	if (start_machine() != 0)
		stopped(error_text);
	bmadam_apply_view();
	publish_media();
	if (bmadam_profiles_message()[0] != '\0')
		osd_notify(bmadam_profiles_message());

	last_second = host_time();
	frames_at_second = adam_frames();
	for (;;) {
		double now;

		if (bmadam_read_input()) {
			bmadam_release_keys();
			bmadam_menu();
			bmadam_drop_mouse();
			bmadam_apply_view();
			bmadam_screen_copy(TRUE);
			frame_due = 0.0;
			last_second = host_time();
			frames_at_second = adam_frames();
		}

		/* A frame: the machine runs until its next vertical retrace. */
		adam_run_frame();
		bmadam_cheats_frame();
		modem_poll();
		bmadam_sound_frame();

		if (!osd_view) {
			int w, h;
			double aspect;
			bmadam_screen_copy(FALSE);
			bmadam_screen_view(&w, &h, &aspect);
			bmadam_draw_disk_activity(fb_pixels, fb_pitch_px, w, h);
			if (osd_draw_notification(fb_pixels, fb_pitch_px, w, h))
				bmadam_screen_dirty_bottom();
		}
		host_video_present(vsync_lock);
		if (!vsync_lock) {
			/* Paced by the clock instead. */
			double period = 1.0 / adam_rate();
			now = host_time();
			if (frame_due == 0.0 || now - frame_due > 0.25)
				frame_due = now;
			frame_due += period;
			if (frame_due > now)
				host_sleep_us((unsigned) ((frame_due - now) * 1000000.0));
		}

		now = host_time();
		if (now - last_second >= 1.0) {
			speed_percent = (int) ((adam_frames() - frames_at_second) / (now - last_second)
			                       / adam_rate() * 100.0 + 0.5);
			report_card(now);
			last_second = now;
			frames_at_second = adam_frames();
			match_display_rate();
			bmadam_printer_poll();
			bmadam_log_keys();
			sync_files(FALSE);
			bmadam_check_usb_sticks();
			publish_media();
			show_network_address();
			check_fujinet();
		}
		handle_requests();
	}
}
