/*
 * statusbar.c - the disk activity line, for BMAdam.
 *
 * As in BMCoco, BMApple2, BMAtariST and BMTI994A: while the ADAM uses a
 * disk or data pack drive, a red light and "DSK" are shown at the bottom
 * left of the picture, and for a moment after, so a program
 * stuck loading can be seen to be. The disk_activity option (Video, Show
 * Disk Activity) turns it off.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>

#include "../host.h"
#include "bmadam.h"
#include "osd.h"
#include "adam_machine.h"

static double shown_until;
static double lit_until;

void bmadam_draw_disk_activity(uint16_t *fb, int pitch_px, int w, int h)
{
	double now;
	if (!bmadam_disk_activity())
		return;
	now = host_time();
	if (adam_media_active()) {
		lit_until = now + 0.1;
		shown_until = now + 1.5;
	}
	if (now > shown_until)
		return;
	osd_draw_disk_status(fb, pitch_px, w, h, "DSK", now <= lit_until, FALSE);
	bmadam_screen_dirty_bottom();
}
