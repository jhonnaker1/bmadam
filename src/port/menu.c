/*
 * menu.c - the BMAdam menu.
 *
 * F12, a gamepad's Home button or Select+Start open it. Everything about
 * the emulated machine (the cartridge, the disks and data pack, the reset
 * switches, ADAM or ColecoVision, the hand controllers) and BMAdam's own
 * settings (video, sound, network, power), all kept in bmadam.cfg.
 *
 * From BMTI994A's menu.c (after BMCoco's, BMApple2's and BMAtariST's).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#include "../host.h"
#include "bmadam.h"
#include "osd.h"
#include "adam_machine.h"
#include "blank_media.h"
#include "printer.h"
#include "profiles.h"

#ifndef BMADAM_VERSION
#define BMADAM_VERSION "dev"
#endif

#define WPA_CONFIG "wpa_supplicant.conf"

/* Something changed that only takes effect after a reboot. */
static int reboot_needed;

/* Where the file browser was last for each kind of file ("" until it's
   first used). */
static char cart_dir[256], disk_dir[256];

/* ---- Settings ---------------------------------------------------------- */

static void save_setting(const char *name, const char *value)
{
	if (!bmadam_option_save(name, value))
		osd_message("Cannot save bmadam.cfg", TRUE);
}

static void save_setting_int(const char *name, int value)
{
	char text[16];
	snprintf(text, sizeof(text), "%d", value);
	save_setting(name, text);
}

static int setting_on(const char *name, int default_value)
{
	return bmadam_setting_on(name, default_value);
}

static unsigned check(int on)
{
	return OSD_ITEM_CHECK | (on ? OSD_ITEM_CHECKED : 0);
}

static void power(int off)
{
	bmadam_request_power(off);
	bmadam_idle();
}

static const char *base_name(const char *path)
{
	const char *slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

/* Starts the file browser in the folder last used (DIR_STATE), or DIR on
   the card. */
static int browse(const char *title, char *dir_state, size_t dir_size, const char *dir,
                  const char *const exts[], char *path, size_t size)
{
	if (dir_state[0] == '\0')
		bmadam_card_path(dir_state, dir_size, dir, "");
	return osd_browse(title, dir_state, dir_size, exts, path, size);
}

/* ---- The cartridge ---------------------------------------------------------- */

static const char *const cart_exts[] = {"col", "rom", "bin", NULL};

static const char *cartridge_text(void)
{
	const char *path = adam_cartridge_path();
	return path[0] ? base_name(path) : "(none)";
}

static int cartridge_menu(void)
{
	enum { C_INSERT, C_REMOVE };
	int sel = 1;
	for (;;) {
		struct osd_item items[] = {
			{"Cartridge", cartridge_text(), OSD_ITEM_LABEL, -1},
			{"Insert a Cartridge...", NULL, OSD_ITEM_SUBMENU, C_INSERT},
			{"Take the Cartridge Out", NULL, 0, C_REMOVE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Cartridges are ROM files (.col, .rom,", NULL, OSD_ITEM_LABEL, -1},
			{".bin), up to 1 MB (MegaCart). The game", NULL, OSD_ITEM_LABEL, -1},
			{"starts when it goes in.", NULL, OSD_ITEM_LABEL, -1},
		};
		char path[512];
		int chosen = osd_menu("Cartridge", items, sizeof items / sizeof items[0], &sel);
		switch (chosen) {
		case C_INSERT:
			if (!browse("Insert a Cartridge", cart_dir, sizeof cart_dir, "cartridges",
			            cart_exts, path, sizeof path))
				break;
			if (bmadam_set_cartridge(path) != 0) {
				osd_message("That isn't a cartridge (or it can't be read).", TRUE);
				break;
			}
			return TRUE;
		case C_REMOVE:
			bmadam_set_cartridge(NULL);
			return TRUE;
		default:
			return FALSE;
		}
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Disks and data packs --------------------------------------------------- */

static const char *const disk_exts[] = {"dsk", NULL};
static const char *const ddp_exts[] = {"ddp", NULL};
static char ddp_dir[256];

static const char *drive_name(int drive)
{
	static const char *const names[ADAM_DRIVES] = {
		"Disk Drive 1", "Disk Drive 2", "Disk Drive 3", "Disk Drive 4",
		"Data Drive 1", "Data Drive 2"
	};
	return drive >= 0 && drive < ADAM_DRIVES ? names[drive] : "";
}

/* Writes a new image to PATH, which mustn't exist. */
static int write_blank(const struct blank_kind *kind, const char *path)
{
	static unsigned char data[BLANK_CHUNK];
	unsigned n;
	int ok = TRUE;
	FILE *f = fopen(path, "wb");
	if (f == NULL)
		return FALSE;
	for (n = 0; ok && n < kind->blocks / 4; n++) {
		blank_chunk(kind, path, n, data);
		ok = fwrite(data, sizeof data, 1, f) == 1;
	}
	if (fclose(f) != 0)
		ok = FALSE;
	if (!ok)
		remove(path);
	return ok;
}

/* Makes a new, empty disk or data pack in the card's folder for them and puts
   it in the drive. Returns TRUE if it is in. */
static int new_media(int drive)
{
	int tape = drive >= ADAM_TAPE_DRIVE, n = 0, chosen;
	const char *ext = tape ? ".ddp" : ".dsk", *folder = tape ? "datapacks" : "disks";
	const char *labels[8];
	const struct blank_kind *kinds[8], *k;
	char name[64], path[512];
	struct stat st;
	size_t len;

	for (k = blank_kinds; k->id != NULL && n < 7; k++) {
		if (strcmp(k->ext, ext) != 0)
			continue;
		kinds[n] = k;
		labels[n++] = k->label;
	}
	labels[n] = NULL;
	chosen = osd_choose(tape ? "New Blank Data Pack" : "New Blank Disk", labels, 0);
	if (chosen < 0)
		return FALSE;
	name[0] = '\0';
	if (!osd_edit(tape ? "Name for the Data Pack" : "Name for the Disk", name,
	              sizeof name - 4, FALSE))
		return FALSE;
	/* The extension is put on here. */
	len = strlen(name);
	if (len > 4 && strcasecmp(name + len - 4, ext) == 0)
		name[len -= 4] = '\0';
	while (len > 0 && name[len - 1] == ' ')
		name[--len] = '\0';
	if (len == 0 || name[0] == ' ' || name[0] == '.' || strpbrk(name, "/\\:*?\"<>|") != NULL) {
		osd_message("A name can't be empty, start with a space or a dot, or have any of "
		            "/ \\ : * ? \" < > | in it.", TRUE);
		return FALSE;
	}
	strcat(name, ext);
	bmadam_card_path(path, sizeof path, folder, "");
	path[strlen(path) - 1] = '\0';
	mkdir(path, 0777);
	bmadam_card_path(path, sizeof path, folder, name);
	if (stat(path, &st) == 0) {
		osd_message("There is one with that name already.", TRUE);
		return FALSE;
	}
	if (!write_blank(kinds[chosen], path)) {
		osd_message("Cannot write it to the card. Is the card full?", TRUE);
		return FALSE;
	}
	printf("BMAdam: new %s: %s\n", kinds[chosen]->label, path);
	if (bmadam_set_media(drive, path) != 0) {
		osd_message("It was made, but can't be put in the drive.", TRUE);
		return FALSE;
	}
	return TRUE;
}

/* Returns TRUE if the ADAM was started from the drive. */
static int drive_menu(int drive)
{
	enum { D_INSERT, D_EJECT, D_BOOT, D_NEW };
	int tape = drive >= ADAM_TAPE_DRIVE, sel = 1;
	for (;;) {
		const char *name = adam_media_path(drive);
		struct osd_item items[] = {
			{tape ? "Data Pack" : "Disk", name[0] ? base_name(name) : "(empty)",
			 OSD_ITEM_LABEL, -1},
			{tape ? "Insert a Data Pack..." : "Insert a Disk...", NULL, OSD_ITEM_SUBMENU,
			 D_INSERT},
			{"Eject", NULL, 0, D_EJECT},
			{"Insert and Start the ADAM from It...", NULL, OSD_ITEM_SUBMENU, D_BOOT},
			{tape ? "New Blank Data Pack..." : "New Blank Disk...", NULL, OSD_ITEM_SUBMENU,
			 D_NEW},
		};
		char path[512];
		int n = sizeof items / sizeof items[0], chosen;
		/* The ADAM doesn't start from the second data drive. */
		if (drive == ADAM_TAPE_DRIVE_2) {
			n--;
			items[n - 1] = items[n];
		}
		chosen = osd_menu(drive_name(drive), items, n, &sel);
		switch (chosen) {
		case D_NEW:
			if (new_media(drive))
				return FALSE;
			break;
		case D_INSERT:
		case D_BOOT:
			if (tape ? !browse("Insert a Data Pack", ddp_dir, sizeof ddp_dir, "datapacks",
			                   ddp_exts, path, sizeof path)
			         : !browse("Insert a Disk", disk_dir, sizeof disk_dir, "disks", disk_exts,
			                   path, sizeof path))
				break;
			if (bmadam_set_media(drive, path) != 0) {
				osd_message(tape ? "Cannot use that data pack." : "Cannot use that disk image.",
				            TRUE);
				break;
			}
			if (chosen == D_BOOT) {
				bmadam_reset(FALSE);
				return TRUE;
			}
			return FALSE;
		case D_EJECT:
			bmadam_set_media(drive, NULL);
			return FALSE;
		default:
			return FALSE;
		}
		if (osd_closing())
			return FALSE;
	}
}

/* Returns TRUE if the ADAM was started from a drive. */
static int disks_menu(void)
{
	int sel = 0;
	for (;;) {
		int i, n = 0, chosen;
		struct osd_item items[12];
		for (i = 0; i < ADAM_DRIVES; i++) {
			const char *d = adam_media_path(i);
			items[n++] = (struct osd_item){drive_name(i), d[0] ? base_name(d) : "(empty)",
			                               OSD_ITEM_SUBMENU, i};
		}
		items[n++] = (struct osd_item){"", NULL, OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item){"Disks are .dsk files, data packs .ddp.", NULL,
		                               OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item){"The computer reset (Machine) starts", NULL,
		                               OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item){"the ADAM from them, or SmartWriter.", NULL,
		                               OSD_ITEM_LABEL, -1};
		chosen = osd_menu("Disks and Data Packs", items, n, &sel);
		if (chosen < 0)
			return FALSE;
		if (drive_menu(chosen))
			return TRUE;
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Machine ------------------------------------------------------------------ */

/* Returns TRUE if the machine was reset or started again. */
static int machine_menu(void)
{
	enum { M_COMPUTER, M_GAME, M_POWER, M_KIND, M_SGM, M_MEMORY, M_KEYS, M_PRINTER, M_PAPER,
	       M_CLOCK, M_COLUMNS };
	static const char *const units[] = {"None", "Orphanware", "Eve VD-MB", NULL};
	static const char *const kinds[] = {"Coleco ADAM", "ColecoVision", NULL};
	static const char *const memories[] = {"64K", "256K", "512K", "1MB", "2MB", NULL};
	static const char *const memory_values[] = {"64", "256", "512", "1024", "2048"};
	int sel = 0;
	for (;;) {
		int cv = bmadam_colecovision(), printer = setting_on("printer", TRUE);
		int fujinet = setting_on("fujinet", FALSE), clock = setting_on("clock", TRUE);
		int memory = 4;
		while (memory > 0 && atoi(memory_values[memory]) != bmadam_memory_expander())
			memory--;
		struct osd_item items[] = {
			{"Computer Reset", NULL, 0, M_COMPUTER},
			{"Game Reset (the Cartridge)", NULL, 0, M_GAME},
			{"Switch Off and On", NULL, 0, M_POWER},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Machine", kinds[cv], OSD_ITEM_SUBMENU, M_KIND},
			{"Super Game Module", NULL, check(setting_on("sgm", TRUE)), M_SGM},
			{"Memory Expander", cv ? "None" : memories[memory],
			 cv ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, M_MEMORY},
			{"Keyboard Is Hand Controller 1 (F11)", NULL,
			 cv ? OSD_ITEM_LABEL : check(bmadam_keyboard_is_controller()), M_KEYS},
			{"Printer (Saves to the Card)", !cv && fujinet ? "FujiNet's" : NULL,
			 cv || fujinet ? OSD_ITEM_LABEL : check(printer), M_PRINTER},
			{"Start a New Printout", NULL,
			 cv || fujinet || !printer ? OSD_ITEM_LABEL : 0, M_PAPER},
			{"Clock Card (Eve SS-CC)", cv ? "None" : NULL,
			 cv ? OSD_ITEM_LABEL : check(clock), M_CLOCK},
			{"80-Column Unit", units[cv ? COLUMNS80_NONE : bmadam_columns80()],
			 cv ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, M_COLUMNS},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"The ROMs are in the card's roms folder", NULL, OSD_ITEM_LABEL, -1},
			{"(roms/README.txt), printouts in its", NULL, OSD_ITEM_LABEL, -1},
			{"printouts folder.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen = osd_menu("Machine", items, sizeof items / sizeof items[0], &sel), i;
		switch (chosen) {
		case M_COMPUTER:
			if (cv) {
				bmadam_power_cycle();
				return TRUE;
			}
			bmadam_reset(FALSE);
			return TRUE;
		case M_GAME:
			bmadam_reset(TRUE);
			return TRUE;
		case M_POWER:
			bmadam_power_cycle();
			return TRUE;
		case M_KIND:
			i = osd_choose("Machine", kinds, cv);
			if (i >= 0 && i != cv) {
				save_setting("colecovision", i ? "1" : "0");
				bmadam_restart_machine();
				return TRUE;
			}
			break;
		case M_SGM:
			save_setting("sgm", setting_on("sgm", TRUE) ? "0" : "1");
			bmadam_restart_machine();
			return TRUE;
		case M_MEMORY:
			i = osd_choose("Memory Expander", memories, memory);
			if (i >= 0 && i != memory) {
				save_setting("memory_expander", memory_values[i]);
				bmadam_restart_machine();
				return TRUE;
			}
			break;
		case M_KEYS:
			bmadam_set_keyboard_controller(!bmadam_keyboard_is_controller());
			break;
		case M_PRINTER:
			/* The ADAM looks for its printer when it starts, but one that
			   comes or goes later does no harm: it isn't started again. */
			save_setting("printer", printer ? "0" : "1");
			bmadam_printer_changed();
			break;
		case M_PAPER:
			bmadam_printer_finish();
			osd_message("What is printed next goes in a new file.", TRUE);
			break;
		case M_CLOCK:
			save_setting("clock", clock ? "0" : "1");
			adam_set_clock(!clock);
			break;
		case M_COLUMNS:
			i = osd_choose("80-Column Unit", units, bmadam_columns80());
			if (i >= 0 && i != bmadam_columns80()) {
				save_setting("columns80", bmadam_columns80_value(i));
				adam_set_columns80(i);
			}
			break;
		default:
			return FALSE;
		}
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Hand controllers ----------------------------------------------------- */

static void joysticks_menu(void)
{
	enum { J_ONE, J_TWO, J_SUPER1, J_SUPER2, J_MOUSE, J_SPEED, J_REVERSE };
	static const char *const speeds[] = {"Slow", "Normal", "Fast", NULL};
	int sel = 0;
	for (;;) {
		const char *names[JOY_SOURCES + 1], *uses[MOUSE_USES + 1];
		int used = bmadam_mouse_use() != MOUSE_NONE;
		struct osd_item items[] = {
			{"Hand Controller 1", bmadam_joystick_source_name(bmadam_joystick_source(0)),
			 OSD_ITEM_SUBMENU, J_ONE},
			{"Hand Controller 2", bmadam_joystick_source_name(bmadam_joystick_source(1)),
			 OSD_ITEM_SUBMENU, J_TWO},
			{"1 Is a Super Action Controller", NULL, check(bmadam_super_action(0)), J_SUPER1},
			{"2 Is a Super Action Controller", NULL, check(bmadam_super_action(1)), J_SUPER2},
			{"Mouse", bmadam_mouse_use_name(bmadam_mouse_use()), OSD_ITEM_SUBMENU, J_MOUSE},
			{"Mouse Speed", speeds[bmadam_mouse_speed()],
			 used ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, J_SPEED},
			{"Mouse Turns the Other Way", NULL,
			 used ? check(bmadam_mouse_reverse()) : OSD_ITEM_LABEL, J_REVERSE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"The mouse can be the wheel or roller", NULL, OSD_ITEM_LABEL, -1},
			{"of games made for one.", NULL, OSD_ITEM_LABEL, -1},
			{"Gamepads: A and B are the buttons,", NULL, OSD_ITEM_LABEL, -1},
			{"X and Start keypad 1, Y 2, L *, R #.", NULL, OSD_ITEM_LABEL, -1},
			{"X and Y are a Super Action", NULL, OSD_ITEM_LABEL, -1},
			{"Controller's third and fourth.", NULL, OSD_ITEM_LABEL, -1},
			{"The numeric keypad is controller 1's", NULL, OSD_ITEM_LABEL, -1},
			{"keypad; with the keyboard as the", NULL, OSD_ITEM_LABEL, -1},
			{"controller (F11) the arrows move it,", NULL, OSD_ITEM_LABEL, -1},
			{"Space and Alt are its buttons, Z and", NULL, OSD_ITEM_LABEL, -1},
			{"X a Super Action Controller's others.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen = osd_menu("Hand Controllers", items, sizeof items / sizeof items[0], &sel),
		    i;
		if (chosen < 0)
			return;
		if (chosen == J_SUPER1 || chosen == J_SUPER2) {
			i = chosen == J_SUPER2;
			bmadam_set_super_action(i, !bmadam_super_action(i));
			continue;
		}
		if (chosen == J_REVERSE) {
			bmadam_set_mouse_reverse(!bmadam_mouse_reverse());
			continue;
		}
		if (chosen == J_MOUSE || chosen == J_SPEED) {
			for (i = 0; i < MOUSE_USES; i++)
				uses[i] = bmadam_mouse_use_name(i);
			uses[MOUSE_USES] = NULL;
			i = chosen == J_MOUSE ? osd_choose("Mouse", uses, bmadam_mouse_use())
			                      : osd_choose("Mouse Speed", speeds, bmadam_mouse_speed());
			if (i >= 0 && chosen == J_MOUSE)
				bmadam_set_mouse_use(i);
			else if (i >= 0)
				bmadam_set_mouse_speed(i);
			if (osd_closing())
				return;
			continue;
		}
		for (i = 0; i < JOY_SOURCES; i++)
			names[i] = bmadam_joystick_source_name(i);
		names[JOY_SOURCES] = NULL;
		i = osd_choose(chosen ? "Hand Controller 2" : "Hand Controller 1", names,
		               bmadam_joystick_source(chosen));
		if (i >= 0)
			bmadam_set_joystick_source(chosen, i);
		if (osd_closing())
			return;
	}
}

/* ---- Video -------------------------------------------------------------- */

static const char *vsync_mode(void)
{
	const char *mode = host_option("vsync", "auto");
	if (strcmp(mode, "on") == 0 || strcmp(mode, "1") == 0)
		return "On";
	if (strcmp(mode, "off") == 0 || strcmp(mode, "0") == 0)
		return "Off";
	return bmadam_vsync_locked() ? "Auto (locked)" : "Auto (timer)";
}

/* The picture's height as a percentage of the screen's (the scale option):
   less for a TV that cuts off the edges (overscan). From BMCoco. */
static int screen_size(void)
{
	double scale = host_option_double("scale", 1.0);
	if (scale <= 0.1 || scale > 1.0)
		scale = 1.0;
	return (int) (scale * 100.0 + 0.5);
}

static void choose_screen_size(void)
{
	static const char *const choices[] = {
		"100%: fill the screen", "95%", "90%", "85%", "80%", NULL
	};
	static const int sizes[] = {100, 95, 90, 85, 80};
	int size = screen_size(), current = 0, k, i;
	char text[16];
	for (k = 1; k < 5; k++) {
		int d = sizes[k] - size, best = sizes[current] - size;
		if ((d < 0 ? -d : d) < (best < 0 ? -best : best))
			current = k;
	}
	i = osd_choose("Screen Size", choices, current);
	if (i < 0)
		return;
	snprintf(text, sizeof text, "%d.%02d", sizes[i] / 100, sizes[i] % 100);
	save_setting("scale", text);
	bmadam_video_settings_changed();
}

static void video_menu(void)
{
	enum { V_SIZE, V_VSYNC, V_RESOLUTION, V_SHADER, V_CURVATURE, V_SMOOTH,
	       V_ACTIVITY, V_PALETTE };
	/* The Pi 5 only: its firmware ignores hdmi_mode (from BMA800XL). */
	static const char *const resolutions[] = {"auto", "1920x1080", "1280x720", NULL};
	static const char *const resolution_names[] = {"Auto", "1920x1080", "1280x720", NULL};
	int sel = 0;
	for (;;) {
		const char *res = host_option("resolution", "auto");
		int res_index = 0, n_items, k;
		char size_text[8];
		snprintf(size_text, sizeof size_text, "%d%%", screen_size());
		for (k = 0; resolutions[k] != NULL; k++)
			if (strcmp(res, resolutions[k]) == 0)
				res_index = k;
		struct osd_item items[] = {
			{"Screen Size", size_text, OSD_ITEM_SUBMENU, V_SIZE},
			{"Frame Lock", vsync_mode(), OSD_ITEM_SUBMENU, V_VSYNC},
			{"Resolution", resolution_names[res_index], OSD_ITEM_SUBMENU, V_RESOLUTION},
			{"CRT Effect (reboot)", NULL, check(setting_on("crt_shader", FALSE)), V_SHADER},
			{"CRT Curvature (reboot)", NULL, check(setting_on("crt_curvature", FALSE)), V_CURVATURE},
			{"Smooth Scaling (reboot)", NULL, check(setting_on("smooth", FALSE)), V_SMOOTH},
			{"Show Disk Activity", NULL, check(bmadam_disk_activity()), V_ACTIVITY},
			{"Colours", bmadam_palette_name(bmadam_palette()), OSD_ITEM_SUBMENU, V_PALETTE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"If your TV cuts off the edges, make", NULL, OSD_ITEM_LABEL, -1},
			{"the Screen Size smaller.", NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen, i;
		n_items = sizeof(items) / sizeof(items[0]);
		if (!host_display_resolution_choice()) {
			/* Resolution is only for the Pi 5 (with video_driver=kms). */
			for (k = 2; k < n_items - 1; k++)
				items[k] = items[k + 1];
			n_items--;
		}
		chosen = osd_menu("Video", items, n_items, &sel);
		switch (chosen) {
		case V_SIZE:
			choose_screen_size();
			break;
		case V_PALETTE: {
			const char *names[BMADAM_PALETTES + 1];
			for (k = 0; k < BMADAM_PALETTES; k++)
				names[k] = bmadam_palette_name(k);
			names[BMADAM_PALETTES] = NULL;
			i = osd_choose("Colours", names, bmadam_palette());
			if (i >= 0)
				bmadam_set_palette(i);
			break;
		}
		case V_ACTIVITY:
			save_setting("disk_activity", bmadam_disk_activity() ? "0" : "1");
			bmadam_set_disk_activity(!bmadam_disk_activity());
			break;
		case V_RESOLUTION:
			i = osd_choose("Resolution", resolution_names, res_index);
			if (i >= 0 && i != res_index) {
				save_setting("resolution", resolutions[i]);
				bmadam_display_mode_changed();
			}
			break;
		case V_CURVATURE:
			save_setting("crt_curvature", setting_on("crt_curvature", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_VSYNC: {
			static const char *const choices[] = {
				"Automatic", "On: follow the display", "Off: keep exact time", NULL
			};
			static const char *const values[] = {"auto", "on", "off"};
			const char *mode = host_option("vsync", "auto");
			int current = strcmp(mode, "on") == 0 ? 1 : strcmp(mode, "off") == 0 ? 2 : 0;
			i = osd_choose("Frame Lock", choices, current);
			if (i >= 0) {
				save_setting("vsync", values[i]);
				bmadam_video_settings_changed();
			}
			break;
		}
		case V_SHADER:
			save_setting("crt_shader", setting_on("crt_shader", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case V_SMOOTH:
			save_setting("smooth", setting_on("smooth", FALSE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		default:
			return;
		}
	}
}

/* ---- Sound ---------------------------------------------------------------- */

static void sound_menu(void)
{
	enum { S_VOLUME, S_OUTPUT };
	static const char *const volumes[] = {
		"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Off", NULL
	};
	static const char *const outputs[] = {"auto", "hdmi", "analog"};
	static const char *const output_names[] = {"Automatic", "HDMI", "Headphone jack", NULL};
	int sel = 0;
	for (;;) {
		const char *out = host_option("audio_out", "auto");
		int out_index = strcmp(out, "hdmi") == 0 ? 1
		                : strcmp(out, "analog") == 0 || strcmp(out, "headphones") == 0 ? 2 : 0;
		char volume[8];
		struct osd_item items[] = {
			{"Volume", volume, OSD_ITEM_SUBMENU, S_VOLUME},
			{"Output (reboot)", output_names[out_index], OSD_ITEM_SUBMENU, S_OUTPUT},
		};
		int chosen, i;
		if (bmadam_volume() == 0)
			snprintf(volume, sizeof volume, "Off");
		else
			snprintf(volume, sizeof volume, "%d%%", bmadam_volume());
		chosen = osd_menu("Sound", items, sizeof(items) / sizeof(items[0]), &sel);
		if (chosen == S_VOLUME) {
			i = osd_choose("Volume", volumes, (100 - bmadam_volume() + 5) / 10);
			if (i >= 0)
				bmadam_set_volume(100 - i * 10);
			continue;
		}
		if (chosen != S_OUTPUT)
			return;
		i = osd_choose("Sound Output", output_names, out_index);
		if (i >= 0 && i != out_index) {
			save_setting("audio_out", outputs[i]);
			reboot_needed = TRUE;
		}
	}
}

/* ---- Network --------------------------------------------------------------- */

/* The Wi-Fi network: its name, and its password (8 to 63 characters,
   written in quotes) or a key worked out from it (64 hex digits, written
   as they are: wifi_psk_raw), as wpa_supplicant.conf has them. From
   BMCoco and BMApple2. */
static char wifi_ssid[33], wifi_psk[65], wifi_country[3];
static int wifi_psk_raw;

static void wpa_path(char *path, size_t size)
{
	const char *root = bmadam_sd_root();
	size_t len = strlen(root);
	snprintf(path, size, "%s%s%s", root, len > 0 && root[len - 1] == '/' ? "" : "/", WPA_CONFIG);
}

/* A value from wpa_supplicant.conf: in quotes up to the last one on the
   line, as wpa_supplicant reads it (so a password may have a " in it), or
   up to the end of the line. Returns whether it was in quotes. */
static int copy_quoted(char *dst, size_t size, const char *src)
{
	const char *end = src + strcspn(src, "\r\n");
	int quoted = FALSE;
	if (*src == '"') {
		const char *last;
		src++;
		for (last = end; last > src && last[-1] != '"'; last--)
			;
		if (last > src) {
			end = last - 1;
			quoted = TRUE;
		}
	} else {
		while (end > src && (end[-1] == ' ' || end[-1] == '\t'))
			end--;
	}
	if ((size_t) (end - src) >= size)
		end = src + size - 1;
	memcpy(dst, src, end - src);
	dst[end - src] = '\0';
	return quoted;
}

static void read_wifi_config(void)
{
	char path[256], line[160];
	FILE *f;
	wifi_ssid[0] = wifi_psk[0] = '\0';
	wifi_psk_raw = FALSE;
	strcpy(wifi_country, "US");
	wpa_path(path, sizeof(path));
	f = fopen(path, "r");
	if (f == NULL)
		return;
	while (fgets(line, sizeof(line), f) != NULL) {
		char *p = line + strspn(line, " \t");
		if (strncmp(p, "country=", 8) == 0)
			copy_quoted(wifi_country, sizeof(wifi_country), p + 8);
		else if (strncmp(p, "ssid=", 5) == 0 && wifi_ssid[0] == '\0')
			copy_quoted(wifi_ssid, sizeof(wifi_ssid), p + 5);
		else if (strncmp(p, "psk=", 4) == 0 && wifi_psk[0] == '\0')
			wifi_psk_raw = !copy_quoted(wifi_psk, sizeof(wifi_psk), p + 4);
	}
	fclose(f);
}

static int write_wifi_config(void)
{
	char path[256];
	FILE *f;
	wpa_path(path, sizeof(path));
	f = fopen(path, "w");
	if (f == NULL)
		return FALSE;
	fprintf(f, "country=%s\n\nnetwork={\n\tssid=\"%s\"\n", wifi_country, wifi_ssid);
	if (wifi_psk[0] != '\0' && wifi_psk_raw)
		fprintf(f, "\tpsk=%s\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else if (wifi_psk[0] != '\0')
		fprintf(f, "\tpsk=\"%s\"\n\tkey_mgmt=WPA-PSK\n", wifi_psk);
	else
		fprintf(f, "\tkey_mgmt=NONE\n");
	fprintf(f, "}\n");
	return fclose(f) == 0;
}

static void edit_wifi(const char *title, char *value, size_t size, int secret)
{
	char text[64];
	snprintf(text, sizeof(text), "%s", value);
	if (osd_edit(title, text, size < sizeof(text) ? size : sizeof(text), secret)) {
		snprintf(value, size, "%s", text);
		if (value == wifi_psk)
			wifi_psk_raw = FALSE;     /* typed: a password */
		if (write_wifi_config())
			reboot_needed = TRUE;
		else
			osd_message("Cannot write " WPA_CONFIG, TRUE);
	}
}

static int compare_signal(const void *a, const void *b)
{
	return ((const struct host_wifi_ap *) b)->signal - ((const struct host_wifi_ap *) a)->signal;
}

/* Returns 1 if a network was chosen, 2 if it also needs a password. */
static int scan_wifi(void)
{
	enum { MAX_APS = 20 };
	static struct host_wifi_ap aps[MAX_APS];
	static char signal[MAX_APS][16];
	struct osd_item items[MAX_APS];
	int n, i, sel = 0, chosen;

	osd_message("Scanning for Wi-Fi networks...", FALSE);
	n = host_wifi_scan(aps, MAX_APS);
	if (n < 0) {
		if (osd_confirm("Wi-Fi is Off", "Switch to Wi-Fi and reboot?")) {
			save_setting("network", "wifi");
			power(0);
		}
		return 0;
	}
	if (n == 0) {
		osd_message("No Wi-Fi networks found.", TRUE);
		return 0;
	}
	qsort(aps, n, sizeof(aps[0]), compare_signal);
	for (i = 0; i < n; i++) {
		snprintf(signal[i], sizeof(signal[i]), "%s%d", aps[i].secure ? "* " : "", aps[i].signal);
		items[i] = (struct osd_item){aps[i].ssid, signal[i], 0, i};
	}
	chosen = osd_menu("Choose a Wi-Fi Network", items, n, &sel);
	if (chosen < 0)
		return 0;
	if (!aps[chosen].secure || strcmp(wifi_ssid, aps[chosen].ssid) != 0) {
		wifi_psk[0] = '\0';
		wifi_psk_raw = FALSE;
	}
	snprintf(wifi_ssid, sizeof(wifi_ssid), "%s", aps[chosen].ssid);
	if (!write_wifi_config()) {
		osd_message("Cannot write " WPA_CONFIG, TRUE);
		return 0;
	}
	save_setting("network", "wifi");
	reboot_needed = TRUE;
	return aps[chosen].secure && wifi_psk[0] == '\0' ? 2 : 1;
}

/* The network clock's line in the Network menu (from BMA800XL). */
static char clock_text[40];
static double next_clock_check;

static int clock_changed(void)
{
	char text[sizeof clock_text];
	enum host_clock_state state;
	unsigned retry;
	int minute;
	if (host_time() < next_clock_check)
		return FALSE;
	next_clock_check = host_time() + 0.5;
	state = host_clock_status(&minute, &retry);
	if (minute >= 0)
		snprintf(text, sizeof text, "%02d:%02d%s", minute / 60, minute % 60,
		         state == HOST_CLOCK_SYNCING ? " (syncing...)" : "");
	else if (state == HOST_CLOCK_SYNCING)
		strcpy(text, "Syncing...");
	else if (state == HOST_CLOCK_IDLE && retry > 0)
		snprintf(text, sizeof text, "Not set (retry in %u min)", (retry + 59) / 60);
	else
		strcpy(text, "Not set");
	if (strcmp(text, clock_text) == 0)
		return FALSE;
	strcpy(clock_text, text);
	return TRUE;
}

static void sync_clock(void)
{
	unsigned retry;
	int minute;
	switch (host_clock_status(&minute, &retry)) {
	case HOST_CLOCK_IDLE: host_clock_sync(); break;
	case HOST_CLOCK_OFF: osd_message("Networking is off.", TRUE); break;
	case HOST_CLOCK_WAITING: osd_message("Waiting for the network.", TRUE); break;
	case HOST_CLOCK_SYNCING: break;   /* the menu says so */
	}
}

static void network_menu(void)
{
	enum { N_DEVICE, N_SCAN, N_SSID, N_PASSWORD, N_COUNTRY, N_WEBUI, N_PIN, N_TIMEZONE,
	       N_SYNC, N_FUJINET, N_FUJINET_PORT, N_REBOOT };
	static const char *const devices[] = {"off", "ethernet", "wifi", NULL};
	static const char *const device_names[] = {"Off", "Ethernet", "Wi-Fi", NULL};
	int sel = 2;
	for (;;) {
		char status[64], tz[16], fn_port[8];
		const char *net = host_option("network", "off");
		const char *pin = host_option("webui_pin", "");
		int device = strcmp(net, "ethernet") == 0 ? 1 : strcmp(net, "wifi") == 0 ? 2 : 0;
		int minutes = host_option_int("timezone", 0);
		int chosen, i, fujinet = setting_on("fujinet", FALSE);

		snprintf(fn_port, sizeof fn_port, "%d", host_option_int("fujinet_port", 9997));
		read_wifi_config();
		host_network_status(status, sizeof(status));
		if (minutes == 0)
			strcpy(tz, "UTC");
		else
			snprintf(tz, sizeof(tz), "UTC%+d", minutes / 60);
		{
			struct osd_item items[] = {
				{status, NULL, OSD_ITEM_LABEL, -1},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Network", device_names[device], OSD_ITEM_SUBMENU, N_DEVICE},
				{"Scan for Wi-Fi Networks", NULL, OSD_ITEM_SUBMENU, N_SCAN},
				{"Wi-Fi Network", wifi_ssid[0] ? wifi_ssid : "(none)", OSD_ITEM_SUBMENU, N_SSID},
				{"Wi-Fi Password", wifi_psk[0] ? "********" : "(none)", OSD_ITEM_SUBMENU, N_PASSWORD},
				{"Wi-Fi Country", wifi_country, OSD_ITEM_SUBMENU, N_COUNTRY},
				{"Web UI", NULL, check(setting_on("webui", TRUE)), N_WEBUI},
				{"Web UI PIN", pin[0] ? pin : "(none)", OSD_ITEM_SUBMENU, N_PIN},
				{"Time Zone", tz, OSD_ITEM_SUBMENU, N_TIMEZONE},
				{"Sync Time Now", clock_text, 0, N_SYNC},
				{"FujiNet (FujiNet-PC)", fujinet ? (adam_fujinet_connected() ? "connected"
				                                   : "waiting") : NULL,
				 check(fujinet), N_FUJINET},
				{"FujiNet Port", fn_port, OSD_ITEM_SUBMENU, N_FUJINET_PORT},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Changes apply after a reboot.", NULL, OSD_ITEM_LABEL, -1},
				{"Reboot Now", NULL, 0, N_REBOOT},
			};
			next_clock_check = 0.0;
			clock_changed();
			osd_menu_watch(clock_changed);
			chosen = osd_menu("Network", items, sizeof(items) / sizeof(items[0]), &sel);
			osd_menu_watch(NULL);
		}
		switch (chosen) {
		case N_DEVICE:
			i = osd_choose("Network", device_names, device);
			if (i >= 0 && i != device) {
				save_setting("network", devices[i]);
				reboot_needed = TRUE;
			}
			break;
		case N_SCAN:
			if (scan_wifi() == 2) {
				wifi_psk[0] = '\0';
				edit_wifi("Wi-Fi Password", wifi_psk, sizeof(wifi_psk), TRUE);
			}
			break;
		case N_SSID:
			edit_wifi("Wi-Fi Network Name", wifi_ssid, sizeof(wifi_ssid), FALSE);
			break;
		case N_PASSWORD:
			wifi_psk[0] = '\0';
			edit_wifi("Wi-Fi Password (blank: none)", wifi_psk, sizeof(wifi_psk), TRUE);
			break;
		case N_COUNTRY:
			edit_wifi("Two Letter Country Code", wifi_country, sizeof(wifi_country), FALSE);
			break;
		case N_WEBUI:
			save_setting("webui", setting_on("webui", TRUE) ? "0" : "1");
			reboot_needed = TRUE;
			break;
		case N_PIN: {
			char text[9];
			snprintf(text, sizeof(text), "%s", pin);
			if (osd_edit("Web UI PIN (blank: none)", text, sizeof(text), FALSE)) {
				save_setting("webui_pin", text);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_TIMEZONE: {
			static char labels[27][8];
			static const char *zones[28];
			int h, current = 12;
			for (h = -12; h <= 14; h++) {
				if (h == 0)
					strcpy(labels[h + 12], "UTC");
				else
					snprintf(labels[h + 12], sizeof(labels[0]), "UTC%+d", h);
				zones[h + 12] = labels[h + 12];
				if (h * 60 == minutes)
					current = h + 12;
			}
			zones[27] = NULL;
			h = osd_choose("Time Zone", zones, current);
			if (h >= 0 && h != current) {
				save_setting_int("timezone", (h - 12) * 60);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_SYNC:
			sync_clock();
			break;
		case N_FUJINET:
			/* The machine starts again, with adamcore listening or not. */
			save_setting("fujinet", fujinet ? "0" : "1");
			bmadam_restart_machine();
			break;
		case N_FUJINET_PORT: {
			char text[8];
			snprintf(text, sizeof text, "%s", fn_port);
			if (osd_edit("FujiNet Port (FujiNet-PC's BoIP port)", text, sizeof text, FALSE)
			    && atoi(text) > 0 && atoi(text) < 65536) {
				save_setting("fujinet_port", text);
				reboot_needed = TRUE;
			}
			break;
		}
		case N_REBOOT:
			power(0);
			return;
		default:
			return;
		}
	}
}

/* ---- Information ----------------------------------------------------------- */

static void about(void)
{
	char text[900], status[64];
	int w, h;
	host_display_size(&w, &h);
	host_network_status(status, sizeof(status));
	snprintf(text, sizeof(text),
	         "BMAdam " BMADAM_VERSION "\n"
	         "Bare metal Coleco ADAM emulator for the Raspberry Pi.\n\n"
	         "Emulation: adamcore (GPL 3 or later), by Thomas\n"
	         "Cherryhomes. Based on BMTRS80, BMTI994A, BMAtariST,\n"
	         "BMApple2, BMCoco, BMA800XL and BMC64.\n\n"
	         "Machine: %s\n"
	         "Speed: %d%% of the real machine's\n"
	         "Display: %dx%d %.2f Hz, frames %s\n"
	         "Network: %s",
	         bmadam_machine_text(), bmadam_speed_percent(), w, h,
	         bmadam_refresh_rate(), bmadam_vsync_locked() ? "locked" : "timer paced",
	         status);
	osd_info("About BMAdam", text);
}

static void offer_reboot(void)
{
	if (osd_confirm("Reboot?", "Settings changed that need a reboot."))
		power(0);
}

/* ---- Profiles -------------------------------------------------------------- */

/* Chooses a profile: with OTHERS, not Main nor the one running (those can't
   be deleted). Returns FALSE for none. */
static int choose_profile(const char *title, int others, struct bmadam_profile *chosen)
{
	static struct bmadam_profile list[PROFILES_MAX];
	struct osd_item items[PROFILES_MAX];
	const char *running = bmadam_profile_running()->id;
	int n_all = bmadam_profiles_list(list), n = 0, sel = 0, i;
	for (i = 0; i < n_all; i++) {
		int is_running = strcmp(list[i].id, running) == 0;
		if (others && (is_running || strcmp(list[i].id, PROFILE_MAIN) == 0))
			continue;
		if (is_running)
			sel = n;
		items[n++] = (struct osd_item){list[i].name, is_running ? "running" : NULL, 0, i};
	}
	i = osd_menu(title, items, n, &sel);
	if (i < 0)
		return FALSE;
	*chosen = list[i];
	return TRUE;
}

/* Returns TRUE if the machine was started again as another profile. */
static int profiles_menu(void)
{
	enum { P_SWITCH, P_NEW, P_RENAME, P_DELETE };
	int sel = 0;
	for (;;) {
		static struct bmadam_profile list[PROFILES_MAX];
		const struct bmadam_profile *running = bmadam_profile_running();
		int is_main = strcmp(running->id, PROFILE_MAIN) == 0;
		int can_delete = bmadam_profiles_list(list) > (is_main ? 1 : 2);
		struct osd_item items[] = {
			{"Switch to", running->name, OSD_ITEM_SUBMENU, P_SWITCH},
			{"New from the Settings Now", NULL, OSD_ITEM_SUBMENU, P_NEW},
			{"Rename This Profile", NULL, is_main ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, P_RENAME},
			{"Delete a Profile", NULL, can_delete ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, P_DELETE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Each is an ADAM or a ColecoVision with", NULL, OSD_ITEM_LABEL, -1},
			{"its own cartridge, disks, data pack,", NULL, OSD_ITEM_LABEL, -1},
			{"controllers and colours. The rest is", NULL, OSD_ITEM_LABEL, -1},
			{"the same in all. Switching starts the", NULL, OSD_ITEM_LABEL, -1},
			{"machine again.", NULL, OSD_ITEM_LABEL, -1},
		};
		struct bmadam_profile p;
		char name[PROFILE_NAME_MAX + 1], text[80], why[160];
		int ok = TRUE;
		switch (osd_menu("Profiles", items, sizeof items / sizeof items[0], &sel)) {
		case P_SWITCH:
			if (!choose_profile("Switch to", FALSE, &p) || strcmp(p.id, running->id) == 0)
				break;
			ok = bmadam_profile_switch(p.id, why, sizeof why);
			if (ok)
				return TRUE;
			break;
		case P_NEW:
			name[0] = '\0';
			if (osd_edit("Name of the New Profile", name, sizeof name, FALSE) && name[0]) {
				ok = bmadam_profile_create(name, why, sizeof why);
				if (ok) {
					snprintf(text, sizeof text, "Now running as %s.", name);
					osd_message(text, TRUE);
				}
			}
			break;
		case P_RENAME:
			snprintf(name, sizeof name, "%s", running->name);
			if (osd_edit("Profile Name", name, sizeof name, FALSE) && name[0])
				ok = bmadam_profile_rename(running->id, name, why, sizeof why);
			break;
		case P_DELETE:
			if (!choose_profile("Delete a Profile", TRUE, &p))
				break;
			snprintf(text, sizeof text, "%s: its files are kept.", p.name);
			if (osd_confirm("Delete Profile?", text))
				ok = bmadam_profile_delete(p.id, why, sizeof why);
			break;
		default:
			return FALSE;
		}
		if (!ok)
			osd_message(why, TRUE);
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Main menu ---------------------------------------------------------------- */

void bmadam_menu(void)
{
	enum { M_CART, M_DISKS, M_COMPUTER, M_GAME, M_MACHINE, M_PROFILES, M_JOYSTICKS,
	       M_VIDEO, M_SOUND, M_NETWORK, M_ABOUT, M_REBOOT, M_OFF };
	static int sel = 0;
	char title[48], speed[48];

	snprintf(title, sizeof(title), "BMAdam %s", BMADAM_VERSION);
	reboot_needed = FALSE;
	osd_open();
	for (;;) {
		int running = adam_running(), cv = bmadam_colecovision();
		struct osd_item items[] = {
			{"Cartridge", cartridge_text(), OSD_ITEM_SUBMENU, M_CART},
			{"Disks and Data Packs", NULL, cv ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, M_DISKS},
			{cv ? "Reset" : "Computer Reset", NULL, 0, M_COMPUTER},
			{"Game Reset (the Cartridge)", NULL, cv ? OSD_ITEM_LABEL : 0, M_GAME},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Machine", bmadam_machine_text(), OSD_ITEM_SUBMENU, M_MACHINE},
			{"Profiles", bmadam_profile_running()->name, OSD_ITEM_SUBMENU, M_PROFILES},
			{"Hand Controllers", NULL, OSD_ITEM_SUBMENU, M_JOYSTICKS},
			{"Video", NULL, OSD_ITEM_SUBMENU, M_VIDEO},
			{"Sound", NULL, OSD_ITEM_SUBMENU, M_SOUND},
			{"Network", NULL, OSD_ITEM_SUBMENU, M_NETWORK},
			{"About", NULL, OSD_ITEM_SUBMENU, M_ABOUT},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Reboot", NULL, 0, M_REBOOT},
			{"Shut Down", NULL, 0, M_OFF},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{speed, NULL, OSD_ITEM_LABEL, -1},
		};
		int chosen, leave = FALSE;
		snprintf(speed, sizeof speed, "Running at %d%% of the %s's speed.",
		         bmadam_speed_percent(), cv ? "ColecoVision" : "ADAM");
		chosen = osd_menu(title, items, sizeof(items) / sizeof(items[0]), &sel);

		if (!running && chosen >= M_CART && chosen <= M_GAME) {
			osd_message("The machine isn't running: its ROMs aren't on the card.", TRUE);
			continue;
		}
		switch (chosen) {
		case M_CART: leave = cartridge_menu(); break;
		case M_DISKS: leave = disks_menu(); break;
		case M_COMPUTER:
			if (cv)
				bmadam_power_cycle();
			else
				bmadam_reset(FALSE);
			leave = TRUE;
			break;
		case M_GAME: bmadam_reset(TRUE); leave = TRUE; break;
		case M_MACHINE: leave = machine_menu() && adam_running(); break;
		case M_PROFILES: leave = profiles_menu(); break;
		case M_JOYSTICKS: joysticks_menu(); break;
		case M_VIDEO: video_menu(); break;
		case M_SOUND: sound_menu(); break;
		case M_NETWORK: network_menu(); break;
		case M_ABOUT: about(); break;
		case M_REBOOT:
			if (osd_confirm("Reboot", "Reboot BMAdam?"))
				power(0);
			break;
		case M_OFF:
			if (osd_confirm("Shut Down", "Shut down? It's then safe to switch off."))
				power(1);
			break;
		default:
			leave = TRUE;
			break;
		}
		if (leave || osd_closing() || bmadam_pending_requests())
			break;
	}
	if (reboot_needed && !osd_closing())
		offer_reboot();
	osd_close();
}
