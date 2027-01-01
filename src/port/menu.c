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
#include "bbs_text.h"
#include "bmadam.h"
#include "modem.h"
#include "osd.h"
#include "adam_machine.h"
#include "blank_media.h"
#include "cheats.h"
#include "hard_drive_boot.h"
#include "printer.h"
#include "profiles.h"
#include "snapshots.h"

/* For the menus of a fixed length: their help must not end up off the screen. */
#define FITS_THE_SCREEN(items)                                                                  \
	_Static_assert(sizeof(items) / sizeof(items[0]) <= OSD_LIST_ROWS, "the menu is too long")

#ifndef BMADAM_VERSION
#define BMADAM_VERSION "dev"
#endif

#ifdef BMADAM_DESKTOP
#define PRINTER_ITEM "Printer (Saves to a File)"
#define CHEATS_ITEM "OpenAdam's cheats folder."
#ifdef __APPLE__
#define FULL_SCREEN_KEY "Cmd+Enter"
#else
#define FULL_SCREEN_KEY "Alt+Enter"
#endif
#define ROMS_ITEM "OpenAdam's roms folder has the ROMs,"
#else
#define PRINTER_ITEM "Printer (Saves to the Card)"
#define CHEATS_ITEM "the card's cheats folder."
#define ROMS_ITEM "The card's roms folder has the ROMs,"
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
		osd_message("Cannot save " BMADAM_SETTINGS_FILE, TRUE);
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
#ifdef BMADAM_DESKTOP
	/* The computer's own file dialog: any folder, any drive. */
	return host_choose_file(title, dir_state, (unsigned) dir_size, exts, path, (unsigned) size);
#else
	return osd_browse(title, dir_state, dir_size, exts, path, size);
#endif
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

/* Asks for a new image's name and makes it a path in the card's FOLDER, which is
   made if it isn't there. FALSE if there is no such name, or it is taken. */
static int new_image_path(const char *title, const char *folder, const char *ext, char *path,
                          size_t size)
{
	char name[64];
	struct stat st;
	size_t len;
	name[0] = '\0';
	if (!osd_edit(title, name, sizeof name - 4, FALSE))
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
	bmadam_card_path(path, size, folder, "");
	path[strlen(path) - 1] = '\0';
	mkdir(path, 0777);
	bmadam_card_path(path, size, folder, name);
	if (stat(path, &st) == 0) {
		osd_message("There is one with that name already.", TRUE);
		return FALSE;
	}
	return TRUE;
}

/* Makes a new, empty disk or data pack in the card's folder for them and puts
   it in the drive. Returns TRUE if it is in. */
static int new_media(int drive)
{
	int tape = drive >= ADAM_TAPE_DRIVE, n = 0, chosen;
	const char *ext = tape ? ".ddp" : ".dsk", *folder = tape ? "datapacks" : "disks";
	const char *labels[8];
	const struct blank_kind *kinds[8], *k;
	char path[512];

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
	if (!new_image_path(tape ? "Name for the Data Pack" : "Name for the Disk", folder, ext, path,
	                    sizeof path))
		return FALSE;
	if (!write_blank(kinds[chosen], path)) {
		osd_message(BMADAM_CANNOT_WRITE, TRUE);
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

/* ---- Hard drives -------------------------------------------------------------- */

static const char *const hard_exts[] = {"hdd", "img", NULL};
static char hard_dir[256];
static const char *const hard_drive_names[ADAM_HARD_DRIVES] = {"Hard Drive 1", "Hard Drive 2"};

/* Sizes that AJM Software's hard disk system can divide. (Its third, 64 MB, is
   65,536K, which its 16-bit sums make 0.) Version 3.9 only manages 20 MB. */
static const struct drive_size {
	unsigned short cylinders;
	unsigned char heads, sectors;
} drive_sizes[] = {{615, 4, 17}, {560, 6, 26}};

/* The first sector of a new drive: the loader, and the least of a table that
   AJM's system takes for a drive's. Dividing the drive writes the real one. */
static void first_sector(unsigned char *s, const struct drive_size *size)
{
	memcpy(s, hard_drive_boot, 512);
	s[3] = size->cylinders & 255;
	s[4] = size->cylinders >> 8;
	s[5] = size->heads - 1;
	s[6] = size->sectors;
	s[7] = size->heads * size->sectors;
	s[9] = 2;        /* two volumes, of 8 times 256 blocks each */
	s[10] = s[11] = 8;
	s[21] = 8;       /* where the second starts */
}

/* Writes an empty drive. It takes a while, so the screen says how far it is.
   AJM's system tells the drive its number of heads where the last one's number
   goes, so the drive counts with one more and has to be that much bigger. It is
   filled with E5H, an empty directory to CP/M and TDOS. */
static int write_blank_drive(const char *path, const struct drive_size *size)
{
	static unsigned char empty[65536];
	const unsigned total = 512u * size->cylinders * (size->heads + 1) * size->sectors;
	unsigned at = 0, n, percent = 101;
	int ok = TRUE;
	FILE *f = fopen(path, "wb");
	if (f == NULL)
		return FALSE;
	memset(empty, 0xe5, sizeof empty);
	for (; ok && at < total; at += n) {
		if (percent != at / (total / 100) / 5 * 5) {
			char text[48];
			percent = at / (total / 100) / 5 * 5;
			snprintf(text, sizeof text, "Making the hard drive: %u%%", percent);
			osd_message(text, FALSE);
			osd_poll_key(FALSE);
		}
		n = total - at < sizeof empty ? total - at : sizeof empty;
		ok = fwrite(empty, 1, n, f) == n;
	}
	if (ok) {
		unsigned char first[512];
		first_sector(first, size);
		ok = fseek(f, 0, SEEK_SET) == 0 && fwrite(first, 1, sizeof first, f) == sizeof first;
	}
	if (fclose(f) != 0)
		ok = FALSE;
	if (!ok)
		remove(path);
	return ok;
}

static int new_hard_drive(int n)
{
	static const char *const labels[] = {"20 MB", "40 MB", NULL};
	char path[512];
	int chosen = osd_choose("New Blank Hard Drive", labels, 1);
	if (chosen < 0 || !new_image_path("Name for the Hard Drive", "harddisks", ".hdd", path,
	                                  sizeof path))
		return FALSE;
	if (!write_blank_drive(path, &drive_sizes[chosen])) {
		osd_message(BMADAM_CANNOT_WRITE, TRUE);
		return FALSE;
	}
	printf("BMAdam: new hard drive, %s: %s\n", labels[chosen], path);
	if (bmadam_set_hard_drive(n, path) != 0) {
		osd_message("It was made, but can't be used.", TRUE);
		return FALSE;
	}
	return TRUE;
}

/* Returns TRUE if a drive came or went: the machine was switched off and on. */
static int hard_drive_menu(int n)
{
	enum { H_USE, H_REMOVE, H_NEW };
	int sel = 1;
	for (;;) {
		const char *name = adam_hard_drive_path(n);
		struct osd_item items[] = {
			{"Image", name[0] ? base_name(name) : "(none)", OSD_ITEM_LABEL, -1},
			{"Connect a Hard Drive...", NULL, OSD_ITEM_SUBMENU, H_USE},
			{"Take It Away", NULL, name[0] ? 0 : OSD_ITEM_LABEL, H_REMOVE},
			{"New Blank Hard Drive...", NULL, OSD_ITEM_SUBMENU, H_NEW},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"The ADAM is switched off and on. It", NULL, OSD_ITEM_LABEL, -1},
			{"needs a disk with a hard disk system", NULL, OSD_ITEM_LABEL, -1},
			{"(AJM Software's, say) to start from.", NULL, OSD_ITEM_LABEL, -1},
		};
		char path[512];
		switch (osd_menu(hard_drive_names[n], items, sizeof items / sizeof items[0], &sel)) {
		case H_USE:
			if (!browse("Connect a Hard Drive", hard_dir, sizeof hard_dir, "harddisks",
			            hard_exts, path, sizeof path))
				break;
			if (strcasecmp(path, adam_hard_drive_path(!n)) == 0) {
				osd_message("That is the other hard drive already.", TRUE);
				break;
			}
			if (bmadam_set_hard_drive(n, path) == 0)
				return TRUE;
			osd_message("That isn't a hard drive's image (or it can't be read).", TRUE);
			break;
		case H_REMOVE:
			bmadam_set_hard_drive(n, NULL);
			return TRUE;
		case H_NEW:
			if (new_hard_drive(n))
				return TRUE;
			break;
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
		struct osd_item items[14];
		for (i = 0; i < ADAM_DRIVES; i++) {
			const char *d = adam_media_path(i);
			items[n++] = (struct osd_item){drive_name(i), d[0] ? base_name(d) : "(empty)",
			                               OSD_ITEM_SUBMENU, i};
		}
		for (i = 0; i < ADAM_HARD_DRIVES; i++) {
			const char *h = adam_hard_drive_path(i);
			items[n++] = (struct osd_item){hard_drive_names[i], h[0] ? base_name(h) : "(none)",
			                               bmadam_colecovision() ? OSD_ITEM_LABEL
			                                                     : OSD_ITEM_SUBMENU,
			                               ADAM_DRIVES + i};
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
		if (chosen >= ADAM_DRIVES ? hard_drive_menu(chosen - ADAM_DRIVES) : drive_menu(chosen))
			return TRUE;
		if (osd_closing())
			return FALSE;
	}
}

/* ---- The expansion ROM ---------------------------------------------------------- */

static const char *const rom_exts[] = {"rom", "bin", NULL};
static char rom_dir[512];

/* Returns TRUE if one went in or came out: the ADAM was switched off and on. */
static int expansion_rom_menu(void)
{
	enum { E_INSERT, E_REMOVE };
	int sel = 1;
	for (;;) {
		const char *name = adam_expansion_rom_path();
		struct osd_item items[] = {
			{"ROM", name[0] ? base_name(name) : "(none)", OSD_ITEM_LABEL, -1},
			{"Put In an Expansion ROM...", NULL, OSD_ITEM_SUBMENU, E_INSERT},
			{"Take It Out", NULL, name[0] ? 0 : OSD_ITEM_LABEL, E_REMOVE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"The ADAM is switched off and on, and", NULL, OSD_ITEM_LABEL, -1},
			{"starts the ROM: a hard drive's boot", NULL, OSD_ITEM_LABEL, -1},
			{"ROM or SmartBASIC, say. It isn't a", NULL, OSD_ITEM_LABEL, -1},
			{"cartridge, and holds 32K at most.", NULL, OSD_ITEM_LABEL, -1},
		};
		char path[512];
		switch (osd_menu("Expansion ROM", items, sizeof items / sizeof items[0], &sel)) {
		case E_INSERT:
			if (!browse("Put In an Expansion ROM", rom_dir, sizeof rom_dir, "roms", rom_exts,
			            path, sizeof path))
				break;
			if (bmadam_set_expansion_rom(path) == 0)
				return TRUE;
			osd_message("That isn't an expansion ROM (or it can't be read).", TRUE);
			break;
		case E_REMOVE:
			bmadam_set_expansion_rom(NULL);
			return TRUE;
		default:
			return FALSE;
		}
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Machine ------------------------------------------------------------------ */

/* Returns TRUE if the machine was reset or started again. */
static int machine_menu(void)
{
	enum { M_COMPUTER, M_GAME, M_POWER, M_KIND, M_SGM, M_MEMORY, M_KEYS, M_PRINTER, M_CARD, M_PAPER,
	       M_CLOCK, M_SYNTH, M_VIDEO, M_COLUMNS, M_ROM };
	static const char *const units[] = {"None", "Orphanware", "Eve VD-MB", NULL};
	static const char *const chips[] = {"TMS9928A", "F18A", NULL};
	static const char *const kinds[] = {"Coleco ADAM", "ColecoVision", NULL};
	static const char *const memories[] = {"64K", "256K", "512K", "1MB", "2MB", NULL};
	static const char *const memory_values[] = {"64", "256", "512", "1024", "2048"};
	int sel = 0;
	for (;;) {
		int cv = bmadam_colecovision(), printer = setting_on("printer", TRUE);
		int fujinet = setting_on("fujinet", FALSE), clock = setting_on("clock", TRUE);
		int synth = setting_on("synthesizer", TRUE), parallel = setting_on("printer_card", TRUE);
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
			{"Expansion ROM", cv || !adam_expansion_rom_path()[0] ? "None"
			 : base_name(adam_expansion_rom_path()),
			 cv ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, M_ROM},
			{"Keyboard Is Controller 1 (F11)", NULL,
			 cv ? OSD_ITEM_LABEL : check(bmadam_keyboard_is_controller()), M_KEYS},
			{PRINTER_ITEM, !cv && fujinet ? "FujiNet's" : NULL,
			 cv || fujinet ? OSD_ITEM_LABEL : check(printer), M_PRINTER},
			{"Parallel Printer Card (Saves Too)", NULL,
			 cv ? OSD_ITEM_LABEL : check(parallel), M_CARD},
			{"Start a New Printout", NULL,
			 cv || ((fujinet || !printer) && !parallel) ? OSD_ITEM_LABEL : 0, M_PAPER},
			{"Clock Card (Eve SS-CC)", cv ? "None" : NULL,
			 cv ? OSD_ITEM_LABEL : check(clock), M_CLOCK},
			{"Speech Synthesizer (Lundy)", NULL, check(synth), M_SYNTH},
			{"Video Chip", chips[bmadam_f18a()], OSD_ITEM_SUBMENU, M_VIDEO},
			{"80-Column Unit", units[cv ? COLUMNS80_NONE : bmadam_columns80()],
			 cv ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, M_COLUMNS},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{ROMS_ITEM, NULL, OSD_ITEM_LABEL, -1},
			{"its printouts folder the printouts.", NULL, OSD_ITEM_LABEL, -1},
		};
		FITS_THE_SCREEN(items);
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
		case M_ROM:
			if (expansion_rom_menu())
				return TRUE;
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
		case M_CARD:
			save_setting("printer_card", parallel ? "0" : "1");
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
		case M_SYNTH:
			save_setting("synthesizer", synth ? "0" : "1");
			adam_set_synthesizer(!synth);
			break;
		case M_VIDEO:
			i = osd_choose("Video Chip", chips, bmadam_f18a());
			if (i >= 0 && i != bmadam_f18a()) {
				save_setting("video_chip", i ? "f18a" : "tms9928a");
				bmadam_restart_machine();
				return TRUE;
			}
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
	enum { J_ONE, J_TWO, J_SUPER1, J_SUPER2, J_MOUSE, J_SPEED, J_PAD, J_PAD_SPEED, J_REVERSE };
	static const char *const speeds[] = {"Slow", "Normal", "Fast", NULL};
	int sel = 0;
	for (;;) {
		const char *names[JOY_SOURCES + 1], *uses[MOUSE_USES + 1];
		int used = bmadam_mouse_use() != MOUSE_NONE;
		int pads = bmadam_pad_spinner() != PADSPIN_NONE;
		struct osd_item items[] = {
			{"Hand Controller 1", bmadam_joystick_source_name(bmadam_joystick_source(0)),
			 OSD_ITEM_SUBMENU, J_ONE},
			{"Hand Controller 2", bmadam_joystick_source_name(bmadam_joystick_source(1)),
			 OSD_ITEM_SUBMENU, J_TWO},
			{"1 Is a Super Action Controller", NULL, check(bmadam_super_action(0)), J_SUPER1},
			{"2 Is a Super Action Controller", NULL, check(bmadam_super_action(1)), J_SUPER2},
			{"Mouse as a Spinner", bmadam_mouse_use_name(bmadam_mouse_use()), OSD_ITEM_SUBMENU, J_MOUSE},
			{"Mouse Speed", speeds[bmadam_mouse_speed()],
			 used ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, J_SPEED},
			{"Gamepad as a Spinner", bmadam_pad_spinner_name(bmadam_pad_spinner()),
			 OSD_ITEM_SUBMENU, J_PAD},
			{"Gamepad's Turning Speed", speeds[bmadam_pad_speed()],
			 pads ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, J_PAD_SPEED},
			{"Spinners Turn the Other Way", NULL,
			 used || pads ? check(bmadam_mouse_reverse()) : OSD_ITEM_LABEL, J_REVERSE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"Spinners are for games with a wheel or", NULL, OSD_ITEM_LABEL, -1},
			{"roller: a gamepad's stick turns it.", NULL, OSD_ITEM_LABEL, -1},
			{"Gamepads: A and B are the buttons,", NULL, OSD_ITEM_LABEL, -1},
			{"X and Start keypad 1, Y 2, L *, R #;", NULL, OSD_ITEM_LABEL, -1},
			{"X and Y also Super Action's 3 and 4.", NULL, OSD_ITEM_LABEL, -1},
			{"The numeric keypad is controller 1's.", NULL, OSD_ITEM_LABEL, -1},
			{"Keyboard as the controller (F11): the", NULL, OSD_ITEM_LABEL, -1},
			{"arrows, Space and Alt; Z and X are", NULL, OSD_ITEM_LABEL, -1},
			{"Super Action's other two.", NULL, OSD_ITEM_LABEL, -1},
		};
		FITS_THE_SCREEN(items);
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
		if (chosen == J_PAD || chosen == J_PAD_SPEED) {
			for (i = 0; i < PADSPIN_USES; i++)
				uses[i] = bmadam_pad_spinner_name(i);
			uses[PADSPIN_USES] = NULL;
			i = chosen == J_PAD
			    ? osd_choose("Gamepad as a Spinner", uses, bmadam_pad_spinner())
			    : osd_choose("Gamepad's Turning Speed", speeds, bmadam_pad_speed());
			if (i >= 0 && chosen == J_PAD)
				bmadam_set_pad_spinner(i);
			else if (i >= 0)
				bmadam_set_pad_speed(i);
			if (osd_closing())
				return;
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
#ifdef BMADAM_DESKTOP
		names[JOY_GPIO1] = NULL;       /* a computer has none */
#endif
		i = osd_choose(chosen ? "Hand Controller 2" : "Hand Controller 1", names,
		               bmadam_joystick_source(chosen));
		if (i >= 0)
			bmadam_set_joystick_source(chosen, i);
		if (osd_closing())
			return;
	}
}

/* ---- Video -------------------------------------------------------------- */

#ifndef BMADAM_DESKTOP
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
		FITS_THE_SCREEN(items);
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

#else /* BMADAM_DESKTOP: a window has no TV to fit, and the Pi's CRT shader isn't there */

static void video_menu(void)
{
	enum { V_FULL, V_SMOOTH, V_ACTIVITY, V_PALETTE };
	int sel = 0;
	for (;;) {
		struct osd_item items[] = {
			{"Full Screen (" FULL_SCREEN_KEY ")", NULL, check(host_fullscreen()), V_FULL},
			{"Smooth Scaling", NULL, check(setting_on("smooth", FALSE)), V_SMOOTH},
			{"Show Disk Activity", NULL, check(bmadam_disk_activity()), V_ACTIVITY},
			{"Colours", bmadam_palette_name(bmadam_palette()), OSD_ITEM_SUBMENU, V_PALETTE},
		};
		const char *names[BMADAM_PALETTES + 1];
		int k;
		FITS_THE_SCREEN(items);
		switch (osd_menu("Video", items, sizeof items / sizeof items[0], &sel)) {
		case V_FULL:
			host_set_fullscreen(!host_fullscreen());
			break;
		case V_SMOOTH:
			save_setting("smooth", setting_on("smooth", FALSE) ? "0" : "1");
			break;
		case V_ACTIVITY:
			save_setting("disk_activity", bmadam_disk_activity() ? "0" : "1");
			bmadam_set_disk_activity(!bmadam_disk_activity());
			break;
		case V_PALETTE:
			for (k = 0; k < BMADAM_PALETTES; k++)
				names[k] = bmadam_palette_name(k);
			names[BMADAM_PALETTES] = NULL;
			k = osd_choose("Colours", names, bmadam_palette());
			if (k >= 0)
				bmadam_set_palette(k);
			break;
		default:
			return;
		}
		if (osd_closing())
			return;
	}
}
#endif

/* ---- Sound ---------------------------------------------------------------- */

static void sound_menu(void)
{
	enum { S_VOLUME, S_SPEECH, S_OUTPUT };
	static const char *const volumes[] = {
		"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Off", NULL
	};
	static const char *const speech[] = {
		"200%", "175%", "150%", "125%", "100%", "75%", "50%", "25%", "Off", NULL
	};
	static const char *const outputs[] = {"auto", "hdmi", "analog"};
	static const char *const output_names[] = {"Automatic", "HDMI", "Headphone jack", NULL};
	int sel = 0;
	for (;;) {
		const char *out = host_option("audio_out", "auto");
		int out_index = strcmp(out, "hdmi") == 0 ? 1
		                : strcmp(out, "analog") == 0 || strcmp(out, "headphones") == 0 ? 2 : 0;
		char volume[8], speech_text[8];
		int spoken = adam_settings_now()->speech_volume;
		struct osd_item items[] = {
			{"Volume", volume, OSD_ITEM_SUBMENU, S_VOLUME},
			{"Speech Volume", speech_text, OSD_ITEM_SUBMENU, S_SPEECH},
			{"Output (reboot)", output_names[out_index], OSD_ITEM_SUBMENU, S_OUTPUT},
		};
		FITS_THE_SCREEN(items);
		int chosen, i;
		if (bmadam_volume() == 0)
			snprintf(volume, sizeof volume, "Off");
		else
			snprintf(volume, sizeof volume, "%d%%", bmadam_volume());
		if (spoken == 0)
			snprintf(speech_text, sizeof speech_text, "Off");
		else
			snprintf(speech_text, sizeof speech_text, "%d%%", spoken);
#ifdef BMADAM_DESKTOP
		/* The output is the computer's to choose. */
		chosen = osd_menu("Sound", items, sizeof(items) / sizeof(items[0]) - 1, &sel);
#else
		chosen = osd_menu("Sound", items, sizeof(items) / sizeof(items[0]), &sel);
#endif
		if (chosen == S_VOLUME) {
			i = osd_choose("Volume", volumes, (100 - bmadam_volume() + 5) / 10);
			if (i >= 0)
				bmadam_set_volume(100 - i * 10);
			continue;
		}
		if (chosen == S_SPEECH) {
			/* Beside the games' sound: Volume is for both. */
			i = osd_choose("Speech Volume", speech, (SPEECH_VOLUME_MAX - spoken + 12) / 25);
			if (i >= 0) {
				save_setting_int("speech_volume", SPEECH_VOLUME_MAX - i * 25);
				adam_set_speech_volume(SPEECH_VOLUME_MAX - i * 25);
			}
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

#ifndef BMADAM_DESKTOP       /* the network is the computer's */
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

#endif /* !BMADAM_DESKTOP */

/* ---- The modem ---- */

/* Asks for a number, an address and a name, and adds them to the phone book. */
static void add_number(void)
{
	static const char *const kinds[] = {"As It Comes", "Plain Text (36 columns)",
	                                    "ANSI (80-Column Unit)", NULL};
	static const char *const suffixes[] = {"", "/text", "/ansi"};
	char number[24] = "", address[128] = "", name[41] = "", path[256], line[256];
	struct phone_entry entry, there;
	FILE *f;
	int ok, last = '\n', kind;
	if (!osd_edit("Number to Dial (as 555-1234)", number, sizeof number, FALSE)
	    || !osd_edit("Calls (host:port)", address, sizeof address, FALSE)
	    || !osd_edit("Name", name, sizeof name, FALSE))
		return;
	kind = osd_choose("Its Screens", kinds, 0);
	if (kind < 0)
		return;
	snprintf(line, sizeof line, "%s %s%s %s", number, address, suffixes[kind], name);
	if (!phonebook_line(line, &entry)) {
		osd_message("That isn't a number and an address.", TRUE);
		return;
	}
	if (phonebook_find(entry.number, &there)) {
		osd_message("That number is in the phone book.", TRUE);
		return;
	}
	bmadam_card_path(path, sizeof path, "", PHONEBOOK_FILE);
	/* It may end without a new line. */
	f = fopen(path, "rb");
	if (f != NULL) {
		if (fseek(f, -1, SEEK_END) == 0)
			last = fgetc(f);
		fclose(f);
	}
	f = fopen(path, "ab");
	ok = f != NULL && fprintf(f, "%s%s\n", last == '\n' ? "" : "\n", line) > 0;
	if (f != NULL && fclose(f) != 0)
		ok = FALSE;
	if (!ok)
		osd_message("Cannot write " PHONEBOOK_FILE, TRUE);
}

static void modem_menu(void)
{
	enum { P_ON, P_SPEED, P_HANG_UP, P_ADD, P_ENTRY };
	enum { FIRST = 8, LAST = 6 };
	static const char *const speeds[] = {"300", "1200", "2400", "4800", "9600", NULL};
	static struct phone_entry book[PHONEBOOK_MAX];
	static struct osd_item items[FIRST + PHONEBOOK_MAX + LAST];
	int sel = 0;
	for (;;) {
		int on = adam_settings_now()->modem != NULL, bps = adam_settings_now()->modem_speed;
		int entries = 0, n = 0, speed = 4, chosen, i;
		char call[42], speed_text[16];
		while (speed > 0 && atoi(speeds[speed]) > bps)
			speed--;
		while (entries < PHONEBOOK_MAX && phonebook_entry(entries, &book[entries]))
			entries++;
		modem_status(call, sizeof call);
		snprintf(speed_text, sizeof speed_text, "%d bps", bps);
		items[n++] = (struct osd_item) {"Modem at 5EH", NULL, check(on), P_ON};
		items[n++] = (struct osd_item) {"Speed", speed_text,
		                                on ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, P_SPEED};
		items[n++] = (struct osd_item) {"Hang Up", call,
		                                modem_in_use() ? 0 : OSD_ITEM_LABEL, P_HANG_UP};
		items[n++] = (struct osd_item) {"Add a Number", NULL, OSD_ITEM_SUBMENU, P_ADD};
		items[n++] = (struct osd_item) {"", NULL, OSD_ITEM_LABEL, -1};
		for (i = 0; i < entries; i++)
			items[n++] = (struct osd_item) {book[i].name, book[i].shown, 0, P_ENTRY + i};
		if (entries == 0)
			items[n++] = (struct osd_item) {"(no numbers yet)", NULL, OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item) {"", NULL, OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item) {"Have a terminal program dial a number:", NULL,
		                                OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item) {"it is called over the network. The", NULL,
		                                OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item) {"numbers are in " PHONEBOOK_FILE ".", NULL,
		                                OSD_ITEM_LABEL, -1};
		chosen = osd_menu("Modem", items, n, &sel);
		if (chosen < 0)
			return;
		if (chosen == P_ON) {
			save_setting("modem", on ? "0" : "1");
			adam_set_modem(on ? NULL : &bmadam_phone_line);
		} else if (chosen == P_SPEED) {
			i = osd_choose("Speed", speeds, speed);
			if (i >= 0) {
				save_setting("modem_speed", speeds[i]);
				adam_set_modem_speed(atoi(speeds[i]));
			}
		} else if (chosen == P_HANG_UP) {
			modem_drop();
		} else if (chosen == P_ADD) {
			add_number();
		} else {
			char text[200];
			const struct phone_entry *e = &book[chosen - P_ENTRY];
			snprintf(text, sizeof text, "%s calls %s, port %s%s%s.", e->shown, e->host, e->port,
			         e->raw ? ", without telnet" : "",
			         e->how == BBS_TEXT ? ", as plain text"
			         : e->how == BBS_ANSI ? ", with ANSI" : "");
			osd_message(text, TRUE);
		}
		if (osd_closing())
			return;
	}
}

#ifdef BMADAM_DESKTOP
static void network_menu(void)
{
	enum { N_FUJINET, N_FUJINET_PORT, N_MODEM };
	int sel = 0;
	for (;;) {
		int fujinet = setting_on("fujinet", FALSE), cv = bmadam_colecovision();
		char port[8], call[42];
		snprintf(port, sizeof port, "%d", host_option_int("fujinet_port", 9997));
		if (adam_settings_now()->modem != NULL)
			modem_status(call, sizeof call);
		else
			snprintf(call, sizeof call, "%s", cv ? "None" : "Off");
		struct osd_item items[] = {
			{"FujiNet (FujiNet-PC)", fujinet ? (adam_fujinet_connected() ? "connected"
			                                    : "waiting") : NULL,
			 check(fujinet), N_FUJINET},
			{"FujiNet Port", port, OSD_ITEM_SUBMENU, N_FUJINET_PORT},
			{"Modem (ADAMLink)", call, cv ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, N_MODEM},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"FujiNet-PC has to run on this computer", NULL, OSD_ITEM_LABEL, -1},
			{"and connect to 127.0.0.1 at that port.", NULL, OSD_ITEM_LABEL, -1},
		};
		FITS_THE_SCREEN(items);
		switch (osd_menu("Network", items, sizeof items / sizeof items[0], &sel)) {
		case N_FUJINET:
			save_setting("fujinet", fujinet ? "0" : "1");
			bmadam_restart_machine();
			break;
		case N_FUJINET_PORT:
			if (osd_edit("FujiNet Port (FujiNet-PC's BoIP port)", port, sizeof port, FALSE)
			    && atoi(port) > 0 && atoi(port) < 65536
			    && atoi(port) != host_option_int("fujinet_port", 9997)) {
				save_setting("fujinet_port", port);
				if (fujinet)
					bmadam_restart_machine();
			}
			break;
		case N_MODEM:
			modem_menu();
			break;
		default:
			return;
		}
		if (osd_closing())
			return;
	}
}
#else
static void network_menu(void)
{
	enum { N_DEVICE, N_SCAN, N_SSID, N_PASSWORD, N_COUNTRY, N_WEBUI, N_PIN, N_TIMEZONE,
	       N_SYNC, N_FUJINET, N_FUJINET_PORT, N_MODEM, N_REBOOT };
	static const char *const devices[] = {"off", "ethernet", "wifi", NULL};
	static const char *const device_names[] = {"Off", "Ethernet", "Wi-Fi", NULL};
	int sel = 2;
	for (;;) {
		char status[64], tz[16], fn_port[8], call[42];
		const char *net = host_option("network", "off");
		const char *pin = host_option("webui_pin", "");
		int device = strcmp(net, "ethernet") == 0 ? 1 : strcmp(net, "wifi") == 0 ? 2 : 0;
		int minutes = host_option_int("timezone", 0);
		int chosen, i, fujinet = setting_on("fujinet", FALSE);

		snprintf(fn_port, sizeof fn_port, "%d", host_option_int("fujinet_port", 9997));
		read_wifi_config();
		host_network_status(status, sizeof(status));
		if (adam_settings_now()->modem != NULL)
			modem_status(call, sizeof call);
		else
			snprintf(call, sizeof call, "%s", bmadam_colecovision() ? "None" : "Off");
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
				{"Modem (ADAMLink)", call,
				 bmadam_colecovision() ? OSD_ITEM_LABEL : OSD_ITEM_SUBMENU, N_MODEM},
				{"", NULL, OSD_ITEM_LABEL, -1},
				{"Changes apply after a reboot.", NULL, OSD_ITEM_LABEL, -1},
				{"Reboot Now", NULL, 0, N_REBOOT},
			};
			FITS_THE_SCREEN(items);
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
		case N_MODEM:
			modem_menu();
			if (osd_closing())
				return;
			break;
		case N_REBOOT:
			power(0);
			return;
		default:
			return;
		}
	}
}

#endif /* !BMADAM_DESKTOP */

/* ---- Information ----------------------------------------------------------- */

static void about(void)
{
	char text[900], status[64];
	int w, h;
	host_display_size(&w, &h);
	host_network_status(status, sizeof(status));
	snprintf(text, sizeof(text),
	         BMADAM_NAME " " BMADAM_VERSION "\n"
#ifdef BMADAM_DESKTOP
	         "Coleco ADAM emulator for macOS, Windows and Linux: the "
	         "desktop version of BMAdam.\n\n"
#else
	         "Bare metal Coleco ADAM emulator for the Raspberry Pi.\n\n"
#endif
	         "Emulation: adamcore (GPL 3 or later), by Thomas "
	         "Cherryhomes. Based on BMTRS80, BMTI994A, BMAtariST, "
	         "BMApple2, BMCoco, BMA800XL and BMC64.\n\n"
	         "Machine: %s\n"
	         "Speed: %d%% of the real machine's\n"
	         "Display: %dx%d %.2f Hz, frames %s\n"
	         "Network: %s",
	         bmadam_machine_text(), bmadam_speed_percent(), w, h,
	         bmadam_refresh_rate(), bmadam_vsync_locked() ? "locked" : "timer paced",
	         status);
	osd_info("About " BMADAM_NAME, text);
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

/* ---- Snapshots ---------------------------------------------------------------- */

static const char *const snapshot_exts[] = {SNAPSHOT_EXT, NULL};
static char snapshot_dir[256];

/* Goes back to the one in PATH. TRUE if the machine is that one now. */
static int restore_snapshot(const char *path)
{
	char why[720];
	enum snapshot_answer answer = bmadam_snapshot_open(path, why, sizeof why);
	int ok = answer == SNAPSHOT_YES;
	if (answer != SNAPSHOT_YES)
		printf("Snapshot %s: %s\n", path, why);
	if (answer == SNAPSHOT_ASK && !osd_confirm("Restore the Snapshot?", why)) {
		bmadam_snapshot_close();
		return FALSE;
	}
	if (answer != SNAPSHOT_NO)
		ok = bmadam_snapshot_restore(why, sizeof why);
	bmadam_snapshot_close();
	if (!ok)
		osd_message(why, TRUE);
	return ok;
}

/* Returns TRUE to go on with the machine: saved, or as a snapshot had it. */
static int snapshots_menu(void)
{
	enum { S_SAVE, S_LATEST, S_RESTORE, S_DELETE };
	int sel = 0;
	for (;;) {
		char latest[512] = "", path[512], text[128], why[160];
		int any = bmadam_snapshot_latest(latest, sizeof latest);
		struct osd_item items[] = {
			{"Save One Now (Ctrl+F12)", NULL, 0, S_SAVE},
			{"Restore the Latest", NULL, any ? 0 : OSD_ITEM_LABEL, S_LATEST},
			{"Restore...", NULL, any ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, S_RESTORE},
			{"Delete...", NULL, any ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, S_DELETE},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"The latest is", NULL, OSD_ITEM_LABEL, -1},
			{any ? base_name(latest) : "(none)", NULL, OSD_ITEM_LABEL, -1},
			{"", NULL, OSD_ITEM_LABEL, -1},
			{"A snapshot is the machine as it is, to", NULL, OSD_ITEM_LABEL, -1},
			{"go on from later. Restoring brings its", NULL, OSD_ITEM_LABEL, -1},
			{"cartridge, disks and settings back.", NULL, OSD_ITEM_LABEL, -1},
			{"What programs have saved on the disks", NULL, OSD_ITEM_LABEL, -1},
			{"since isn't undone.", NULL, OSD_ITEM_LABEL, -1},
		};
		switch (osd_menu("Snapshots", items, sizeof items / sizeof items[0], &sel)) {
		case S_SAVE:
			if (bmadam_snapshot_save(path, sizeof path, why, sizeof why)) {
				snprintf(text, sizeof text, "Snapshot: %.100s", path);
				osd_notify(text);
				return TRUE;
			}
			osd_message(why, TRUE);
			break;
		case S_LATEST:
			if (restore_snapshot(latest))
				return TRUE;
			break;
		case S_RESTORE:
			if (browse("Restore a Snapshot", snapshot_dir, sizeof snapshot_dir, SNAPSHOT_FOLDER,
			           snapshot_exts, path, sizeof path)
			    && restore_snapshot(path))
				return TRUE;
			break;
		case S_DELETE:
			if (browse("Delete a Snapshot", snapshot_dir, sizeof snapshot_dir, SNAPSHOT_FOLDER,
			           snapshot_exts, path, sizeof path)
			    && osd_confirm("Delete the Snapshot?", base_name(path)) && remove(path) != 0)
				osd_message("Cannot delete it.", TRUE);
			break;
		default:
			return FALSE;
		}
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Cheats ------------------------------------------------------------------- */

static const char *const cheat_exts[] = {CHEAT_EXT, NULL};
static char cheat_dir[256];

/* Asks what to keep a place at and what to call that, and makes a cheat of it. */
static int make_cheat(uint16_t address, int value)
{
	char number[8], name[60] = "", why[160], *end;
	long n;
	snprintf(number, sizeof number, "%d", value);
	if (!osd_edit("Keep It At (0 to 255)", number, 4, FALSE))
		return FALSE;
	n = strtol(number, &end, 10);
	if (end == number || *end != '\0' || n < 0 || n > 255) {
		osd_message("That isn't a number from 0 to 255.", TRUE);
		return FALSE;
	}
	if (!osd_edit("Name (as Infinite Lives)", name, sizeof name, FALSE) || name[0] == '\0')
		return FALSE;
	if (!bmadam_cheat_add(name, address, (int) n, why, sizeof why)) {
		osd_message(why, TRUE);
		return FALSE;
	}
	osd_notify("The cheat is on, and saved");
	return TRUE;
}

/* Returns TRUE to go on with the game. */
static int find_cheat_menu(void)
{
	enum { F_START = SEARCH_IS + 1, F_PLACE };
	enum { SHOWN = 8 };
	static int sel;
	for (;;) {
		int going = bmadam_search_going(), n = 0, i, chosen;
		int places = going ? bmadam_search_left() : 0;
		struct osd_item items[24];
		char left[24], place[SHOWN][16], now[SHOWN][16];
		uint16_t address[SHOWN];
		int value[SHOWN];
		if (!going) {
			items[n++] = (struct osd_item) {"Start a Search", NULL, 0, F_START};
			items[n++] = (struct osd_item) {"", NULL, OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {"This finds where a game keeps your", NULL,
			                                OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {"lives, or any number. Start a search", NULL,
			                                OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {"in the game. Lose a life, come back", NULL,
			                                OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {"here and choose what the number did.", NULL,
			                                OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {"Repeat it until a few places are left.", NULL,
			                                OSD_ITEM_LABEL, -1};
			sel = 0;
		} else {
			snprintf(left, sizeof left, "%d", places);
			items[n++] = (struct osd_item) {"Places left", left, OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {"It Went Down by 1", NULL, 0, SEARCH_DOWN_1};
			items[n++] = (struct osd_item) {"It Went Up by 1", NULL, 0, SEARCH_UP_1};
			items[n++] = (struct osd_item) {"It Went Down", NULL, 0, SEARCH_DOWN};
			items[n++] = (struct osd_item) {"It Went Up", NULL, 0, SEARCH_UP};
			items[n++] = (struct osd_item) {"It Is the Same", NULL, 0, SEARCH_SAME};
			items[n++] = (struct osd_item) {"It Changed", NULL, 0, SEARCH_CHANGED};
			items[n++] = (struct osd_item) {"It Is This Number...", NULL, OSD_ITEM_SUBMENU,
			                                SEARCH_IS};
			items[n++] = (struct osd_item) {"Start Again", NULL, 0, F_START};
			items[n++] = (struct osd_item) {"", NULL, OSD_ITEM_LABEL, -1};
			if (places == 0)
				items[n++] = (struct osd_item) {"None fits. Start again.", NULL,
				                                OSD_ITEM_LABEL, -1};
			else if (places > SHOWN)
				items[n++] = (struct osd_item) {"Go on with the game and search again.",
				                                NULL, OSD_ITEM_LABEL, -1};
			else
				items[n++] = (struct osd_item) {"Choose one to make a cheat of it:", NULL,
				                                OSD_ITEM_LABEL, -1};
			for (i = 0; places <= SHOWN && i < places; i++) {
				if (!bmadam_search_place(i, &address[i], &value[i]))
					break;
				snprintf(place[i], sizeof place[i], "%04XH", address[i]);
				snprintf(now[i], sizeof now[i], "now %d", value[i]);
				items[n++] = (struct osd_item) {place[i], now[i], 0, F_PLACE + i};
			}
		}
		chosen = osd_menu("Find a Cheat", items, n, &sel);
		if (chosen < 0)
			return FALSE;
		if (chosen == F_START) {
			bmadam_search_start();
			sel = 1;
			osd_notify("Search started: play, then F12");
			return TRUE;
		} else if (chosen >= F_PLACE) {
			if (make_cheat(address[chosen - F_PLACE], value[chosen - F_PLACE]))
				return TRUE;
		} else if (chosen == SEARCH_IS) {
			char text[8] = "";
			if (osd_edit("The Number (0 to 255)", text, 4, FALSE) && text[0] != '\0'
			    && strspn(text, "0123456789") == strlen(text))
				bmadam_search(SEARCH_IS, atoi(text));
		} else {
			bmadam_search((enum cheat_search) chosen, 0);
		}
		if (osd_closing())
			return FALSE;
	}
}

static void delete_cheat(void)
{
	static struct osd_item items[CHEATS_MAX];
	int i, n = 0, sel = 0;
	for (i = 0; bmadam_cheat(i) != NULL; i++)
		if (bmadam_cheat_is_own(i))
			items[n++] = (struct osd_item) {bmadam_cheat(i)->name, NULL, 0, i};
	i = osd_menu("Delete a Cheat", items, n, &sel);
	if (i >= 0 && osd_confirm("Delete the Cheat?", bmadam_cheat(i)->name)
	    && !bmadam_cheat_delete(i))
		osd_message(BMADAM_CANNOT_WRITE, TRUE);
}

/* Returns TRUE to go on with the game. */
static int cheats_menu(void)
{
	enum { C_FIND = CHEATS_MAX, C_FILE, C_OFF, C_DELETE };
	static struct osd_item items[CHEATS_MAX + 16];
	static int sel;
	for (;;) {
		int cheats = bmadam_cheats_load(), on = 0, own = 0, others = 0, n = 0, i, chosen;
		char path[512], why[160];
		items[n++] = (struct osd_item) {"For", bmadam_cheats_program(), OSD_ITEM_LABEL, -1};
		for (i = 0; i < cheats; i++) {
			const struct cheat *c = bmadam_cheat(i);
			items[n++] = (struct osd_item) {c->name, NULL, check(c->on), i};
			on += c->on;
			if (bmadam_cheat_is_own(i))
				own++;
			else
				others++;
		}
		if (cheats == 0)
			items[n++] = (struct osd_item) {"(no cheats for it yet)", NULL, OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item) {"", NULL, OSD_ITEM_LABEL, -1};
		items[n++] = (struct osd_item) {"Find a Cheat", NULL, OSD_ITEM_SUBMENU, C_FIND};
		items[n++] = (struct osd_item) {"Use a Cheat File...", NULL, OSD_ITEM_SUBMENU, C_FILE};
		items[n++] = (struct osd_item) {"Switch All Off", NULL, on ? 0 : OSD_ITEM_LABEL, C_OFF};
		items[n++] = (struct osd_item) {"Delete a Cheat...", NULL,
		                                own ? OSD_ITEM_SUBMENU : OSD_ITEM_LABEL, C_DELETE};
		items[n++] = (struct osd_item) {"", NULL, OSD_ITEM_LABEL, -1};
		if (others > 0) {
			items[n++] = (struct osd_item) {"Files from elsewhere may be for", NULL,
			                                OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {"another version of the game. If one", NULL,
			                                OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {"does nothing, or harm, switch it off.", NULL,
			                                OSD_ITEM_LABEL, -1};
		} else {
			items[n++] = (struct osd_item) {"RetroArch's cheat files (.cht) go in", NULL,
			                                OSD_ITEM_LABEL, -1};
			items[n++] = (struct osd_item) {CHEATS_ITEM, NULL,
			                                OSD_ITEM_LABEL, -1};
		}
		chosen = osd_menu("Cheats", items, n, &sel);
		switch (chosen) {
		case C_FIND:
			if (find_cheat_menu())
				return TRUE;
			break;
		case C_FILE:
			if (!browse("Use a Cheat File", cheat_dir, sizeof cheat_dir, CHEAT_FOLDER,
			            cheat_exts, path, sizeof path))
				break;
			if (!bmadam_cheats_use_file(path, why, sizeof why))
				osd_message(why, TRUE);
			break;
		case C_OFF:
			for (i = 0; i < cheats; i++)
				if (bmadam_cheat(i)->on)
					bmadam_cheat_set(i, FALSE);
			break;
		case C_DELETE:
			delete_cheat();
			break;
		default:
			if (chosen < 0)
				return FALSE;
			bmadam_cheat_set(chosen, !bmadam_cheat(chosen)->on);
			/* What didn't fit on the line can be how to use it. */
			if (bmadam_cheat(chosen)->on && strlen(bmadam_cheat(chosen)->name) > 34)
				osd_message(bmadam_cheat(chosen)->name, TRUE);
			break;
		}
		if (osd_closing())
			return FALSE;
	}
}

/* ---- Main menu ---------------------------------------------------------------- */

void bmadam_menu(void)
{
	enum { M_CART, M_DISKS, M_COMPUTER, M_GAME, M_MACHINE, M_PROFILES, M_JOYSTICKS,
	       M_SNAPSHOTS, M_CHEATS, M_VIDEO, M_SOUND, M_NETWORK, M_ABOUT, M_REBOOT, M_OFF };
	static int sel = 0;
	char title[48], speed[48];

	snprintf(title, sizeof(title), BMADAM_NAME " %s", BMADAM_VERSION);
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
			{"Snapshots", NULL, OSD_ITEM_SUBMENU, M_SNAPSHOTS},
			{"Cheats", NULL, OSD_ITEM_SUBMENU, M_CHEATS},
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
		FITS_THE_SCREEN(items);
		int n_items = sizeof(items) / sizeof(items[0]);
		int chosen, leave = FALSE;
#ifdef BMADAM_DESKTOP
		/* Quit, for Reboot and Shut Down. */
		items[n_items - 4] = (struct osd_item) {"Quit", NULL, 0, M_OFF};
		items[n_items - 3] = items[n_items - 2];
		items[n_items - 2] = items[n_items - 1];
		n_items--;
#endif
		snprintf(speed, sizeof speed, "Running at %d%% of the %s's speed.",
		         bmadam_speed_percent(), cv ? "ColecoVision" : "ADAM");
		chosen = osd_menu(title, items, n_items, &sel);

		if (!running && ((chosen >= M_CART && chosen <= M_GAME) || chosen == M_SNAPSHOTS
		                 || chosen == M_CHEATS)) {
			osd_message("The machine isn't running: it has no ROMs.", TRUE);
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
		case M_SNAPSHOTS: leave = snapshots_menu(); break;
		case M_CHEATS: leave = cheats_menu(); break;
		case M_VIDEO: video_menu(); break;
		case M_SOUND: sound_menu(); break;
		case M_NETWORK: network_menu(); break;
		case M_ABOUT: about(); break;
		case M_REBOOT:
			if (osd_confirm("Reboot", "Reboot BMAdam?"))
				power(0);
			break;
		case M_OFF:
#ifdef BMADAM_DESKTOP
			if (osd_confirm("Quit", "Quit OpenAdam?"))
#else
			if (osd_confirm("Shut Down", "Shut down? It's then safe to switch off."))
#endif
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
