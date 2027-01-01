/*
 * roms.c - the ADAM's ROMs on the card, for BMAdam.
 *
 * Coleco's ROMs are copyrighted and not on the card: the user copies them
 * to its roms folder (roms/README.txt), under the names ADAM emulators
 * have long used or MAME's (adam.zip and coleco.zip, unzipped):
 *
 *   the ColecoVision's BIOS (OS 7), 8K   OS7.ROM, COLECO.ROM, os7.u2,
 *                                        313_10031-4005_73108a.u2
 *   the ADAM's EOS, 8K                   EOS.ROM, or the first half of
 *                                        "eos 6 rev 57 08dd.u22" (16K)
 *   SmartWriter, 32K                     WRITER.ROM, wp_r80.rom
 *
 * and, for the speech of Eve's clock card and of the ADAM Speech Synthesizer,
 * which work without it, the ROM of their SP0256-AL2 chip, 2K: al2.bin, sp0256-al2.bin or sp0256a-al2.bin.
 *
 * A ColecoVision needs only the BIOS; an ADAM all three.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "../host.h"
#include "bmadam.h"

static uint8_t os7[0x2000], eos[0x2000], writer[0x8000], speech[0x800];
static int have_os7, have_eos, have_writer, have_speech, searched;

/* NAME in the roms folder, whatever its case: its first SIZE bytes into
   DATA. The file must have at least that many. */
static int load_rom(const char *name, uint8_t *data, unsigned size)
{
	char dir[256], path[512];
	DIR *d;
	struct dirent *e;
	FILE *f;
	int found = FALSE;
	bmadam_card_path(dir, sizeof dir, "roms", "");
	d = opendir(dir);
	if (d == NULL)
		return FALSE;
	while ((e = readdir(d)) != NULL) {
		if (strcasecmp(e->d_name, name) == 0) {
			bmadam_card_path(path, sizeof path, "roms", e->d_name);
			found = TRUE;
			break;
		}
	}
	closedir(d);
	if (!found)
		return FALSE;
	f = fopen(path, "rb");
	if (f == NULL)
		return FALSE;
	found = fread(data, 1, size, f) == size;
	fclose(f);
	if (found)
		printf("BMAdam: ROM %s\n", path);
	return found;
}

static int load_any(const char *const *names, uint8_t *data, unsigned size)
{
	for (; *names != NULL; names++)
		if (load_rom(*names, data, size))
			return TRUE;
	return FALSE;
}

/* What they can be called. */
static const char *const os7_names[] = {
	"OS7.ROM", "COLECO.ROM", "BIOS.ROM", "os7.u2", "313_10031-4005_73108a.u2", NULL
};
static const char *const eos_names[] = {"EOS.ROM", "eos 6 rev 57 08dd.u22", NULL};
static const char *const writer_names[] = {"WRITER.ROM", "wp_r80.rom", NULL};
static const char *const speech_names[] = {
	"al2.bin", "sp0256-al2.bin", "sp0256a-al2.bin", NULL
};

#ifdef BMADAM_DESKTOP
/* Whether NAME is one of them (for unpacking MAME's zips), and looking again
   after more were copied. */
int bmadam_rom_known(const char *name)
{
	static const char *const *const lists[] = {os7_names, eos_names, writer_names, speech_names};
	unsigned i;
	const char *const *n;
	for (i = 0; i < sizeof lists / sizeof lists[0]; i++)
		for (n = lists[i]; *n != NULL; n++)
			if (strcasecmp(*n, name) == 0)
				return TRUE;
	return FALSE;
}

void bmadam_roms_search_again(void)
{
	searched = FALSE;
}
#endif

void bmadam_roms_find(struct bmadam_roms *roms)
{
	if (!searched) {
		searched = TRUE;
		have_os7 = load_any(os7_names, os7, sizeof os7);
		have_eos = load_any(eos_names, eos, sizeof eos);
		have_writer = load_any(writer_names, writer, sizeof writer);
		have_speech = load_any(speech_names, speech, sizeof speech);
	}
	roms->os7 = have_os7 ? os7 : NULL;
	roms->eos = have_eos ? eos : NULL;
	roms->writer = have_writer ? writer : NULL;
	roms->speech = have_speech ? speech : NULL;
}

const char *bmadam_roms_missing(int colecovision)
{
	struct bmadam_roms roms;
	bmadam_roms_find(&roms);
	if (roms.os7 == NULL)
		return "The ColecoVision's BIOS (OS7.ROM) isn't in the roms folder";
	if (colecovision)
		return "";
	if (roms.eos == NULL && roms.writer == NULL)
		return "The ADAM's ROMs (EOS.ROM and WRITER.ROM) aren't in the roms folder";
	if (roms.eos == NULL)
		return "The ADAM's EOS ROM (EOS.ROM) isn't in the roms folder";
	if (roms.writer == NULL)
		return "The ADAM's SmartWriter ROM (WRITER.ROM) isn't in the roms folder";
	return "";
}
