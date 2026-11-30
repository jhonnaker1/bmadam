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
 * network) are kept in bmadam.cfg in the card's root.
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
#include "osd.h"
#include "adam_machine.h"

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
	const char *value = host_option(name, NULL);
	if (value == NULL || *value == '\0')
		return default_value;
	return strcmp(value, "1") == 0 || strcmp(value, "on") == 0
	    || strcmp(value, "yes") == 0 || strcmp(value, "true") == 0;
}

void bmadam_save_setting(const char *name, const char *value)
{
	if (!host_option_set(name, value) || !host_options_save())
		printf("BMAdam: cannot save %s= in bmadam.cfg\n", name);
}

/* ---- Video ------------------------------------------------------------------- */

static uint16_t *fb_pixels;
static int fb_pitch_px;
static int osd_view;

static double refresh_rate = 60.0;
static int vsync_lock;
static double machine_rate;     /* the ADAM's frame rate the mode was set for */

uint16_t *bmadam_framebuffer(int *pitch_px)
{
	*pitch_px = fb_pitch_px;
	return fb_pixels;
}

static void apply_view(void)
{
	int w, h;
	double aspect;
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
	apply_view();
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
	if (rate == machine_rate)
		return;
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
	apply_view();
	bmadam_screen_copy(TRUE);
}

void bmadam_display_mode_changed(void)
{
	machine_rate = 0.0;
	match_display_rate();
	bmadam_sound_open();
	apply_view();
}

/* ---- Machine ------------------------------------------------------------- */

int bmadam_colecovision(void)
{
	return bmadam_setting_on("colecovision", FALSE);
}

const char *bmadam_machine_text(void)
{
	return bmadam_colecovision() ? "ColecoVision" : "Coleco ADAM";
}

static char error_text[160];

/* The drive's setting in bmadam.cfg: disk1 to disk4, datapack. */
static const char *media_setting(int drive)
{
	static const char *const names[ADAM_DRIVES] = {"disk1", "disk2", "disk3", "disk4", "datapack"};
	return drive >= 0 && drive < ADAM_DRIVES ? names[drive] : "";
}

/* The machine, as bmadam.cfg has it: an ADAM or a ColecoVision (with or
   without the Super Game Module), the cartridge and the media. */
static int start_machine(void)
{
	struct adam_settings s;
	struct bmadam_roms roms;
	const char *missing, *cart;
	int d;
	s.colecovision = bmadam_colecovision();
	missing = bmadam_roms_missing(s.colecovision);
	if (missing[0] != '\0') {
		snprintf(error_text, sizeof error_text, "%s (see roms/README.txt)", missing);
		return -1;
	}
	bmadam_roms_find(&roms);
	s.os7 = roms.os7;
	s.eos = roms.eos;
	s.writer = roms.writer;
	s.sgm = bmadam_setting_on("sgm", TRUE);
	/* FujiNet-PC connects to an ADAM (a ColecoVision has no AdamNet). */
	s.fujinet_port = !s.colecovision && bmadam_setting_on("fujinet", FALSE)
	                 ? host_option_int("fujinet_port", 9997) : 0;
	s.palette = bmadam_palette();
	s.sound_rate = bmadam_setting_on("sound", TRUE) ? bmadam_sound_rate() : 0;
	for (d = 0; d < ADAM_DRIVES; d++) {
		const char *path = host_option(media_setting(d), "");
		if (path[0] != '\0' && adam_media_path(d)[0] == '\0' && adam_media_insert(d, path) != 0)
			printf("BMAdam: %s=%s isn't there\n", media_setting(d), path);
	}
	cart = host_option("cartridge", "");
	if (cart[0] != '\0' && adam_cartridge_path()[0] == '\0' && adam_cartridge_insert(cart) != 0)
		printf("BMAdam: cartridge=%s can't be used\n", cart);
	if (adam_start(&s) != 0) {
		snprintf(error_text, sizeof error_text, "The ROMs in the roms folder can't be used");
		return -1;
	}
	printf("BMAdam: %s%s\n", bmadam_machine_text(),
	       s.colecovision && s.sgm ? " with the Super Game Module" : "");
	machine_rate = 0.0;
	match_display_rate();
	return 0;
}

void bmadam_restart_machine(void)
{
	bmadam_release_keys();
	if (start_machine() != 0)
		osd_message(error_text, TRUE);
}

void bmadam_power_cycle(void)
{
	bmadam_release_keys();
	adam_reset(FALSE, TRUE);
}

void bmadam_reset(int game)
{
	bmadam_release_keys();
	adam_reset(game, FALSE);
}

int bmadam_set_cartridge(const char *path)
{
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

/* ---- Speed --------------------------------------------------------------- */

static int speed_percent = 100;

int bmadam_speed_percent(void)
{
	return speed_percent;
}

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
static void sync_files(void)
{
	int fd;
	adam_media_flush();
	fflush(NULL);
	for (fd = 3; fd < 30; fd++)
		fsync(fd);
}

/* ---- Starting a file ------------------------------------------------------ */

static int has_ext(const char *path, const char *ext)
{
	const char *dot = strrchr(path, '.');
	return dot != NULL && strcasecmp(dot, ext) == 0;
}

/* The web UI's "start this file": a cartridge goes in the slot and starts;
   a disk goes in drive 1, or a data pack in the data drive, and the ADAM
   starts from it (its computer reset). */
static void autostart(const char *path)
{
	static char usb_path[620];
	/* A file on a USB stick comes as the stick's own path ("USB:/x.dsk");
	   it goes in as the card's folder for the stick ("/USB:/x.dsk",
	   fswrap.c), as the menu has it, so bmadam.cfg names it the same way. */
	if (path[0] != '/' && strncasecmp(path, "USB", 3) == 0 && strchr(path, ':') != NULL) {
		snprintf(usb_path, sizeof usb_path, "/%s", path);
		path = usb_path;
	}
	printf("Web UI: starting %s\n", path);
	if (has_ext(path, ".col") || has_ext(path, ".rom") || has_ext(path, ".bin")) {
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
	return request_power >= 0 || request_coldstart || request_autostart;
}

static void power(int off)
{
	printf("%s\n", off ? "Shutting down" : "Rebooting");
	sync_files();
	if (off)
		host_power_off();
	else
		host_reboot();
}

static void handle_requests(void)
{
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

static double last_sync_time;

void bmadam_idle(void)
{
	double now = host_time();
	bmadam_feed_silence();
	if (now - last_sync_time >= 1.0) {
		last_sync_time = now;
		sync_files();
		bmadam_check_usb_sticks();
	}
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
	snprintf(text, sizeof text, "%s.\n\nCopy the ROM files to the card (with the web UI, or "
	         "in a computer), then reboot. F12 opens the menu.", why);
	printf("BMAdam: %s\n", why);
	for (;;) {
		osd_open();
		osd_message(text, FALSE);
		while (!bmadam_read_input()) {
			bmadam_idle();
			handle_requests();
			host_video_present(TRUE);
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
	clear_framebuffer();
	bmadam_screen_init(fb_pixels, fb_pitch_px);
	apply_view();
	host_display_match_rate(adam_rate());
	measure_refresh_rate();

	bmadam_sound_open();
	if (start_machine() != 0)
		stopped(error_text);
	apply_view();

	last_second = host_time();
	frames_at_second = adam_frames();
	for (;;) {
		double now;

		if (bmadam_read_input()) {
			bmadam_release_keys();
			bmadam_menu();
			apply_view();
			bmadam_screen_copy(TRUE);
			frame_due = 0.0;
			last_second = host_time();
			frames_at_second = adam_frames();
		}

		/* A frame: the machine runs until its next vertical retrace. */
		adam_run_frame();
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
			last_second = now;
			frames_at_second = adam_frames();
			match_display_rate();
			sync_files();
			bmadam_check_usb_sticks();
			show_network_address();
			check_fujinet();
		}
		handle_requests();
	}
}
