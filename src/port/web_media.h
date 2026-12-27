/*
 * web_media.h - the web UI puts disks, data packs and cartridges in and takes
 * them out while the machine runs (platform.c). From BMAtariST, through
 * BMTI994A; BMA800XL's media requests are the model.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_WEB_MEDIA_H_
#define BMADAM_WEB_MEDIA_H_

/* Slots 0 to 3 are disk drives 1 to 4. */
#define BMADAM_SLOT_DATA_DRIVE 4
#define BMADAM_SLOT_DATA_DRIVE_2 5
#define BMADAM_SLOT_CARTRIDGE 6
#define BMADAM_MEDIA_SLOTS 7
#define BMADAM_MEDIA_PATH_MAX 620

#ifdef __cplusplus
extern "C" {
#endif

/* For the web UI, which runs on another core: the emulator does it between
   frames. PATH is the image to put in SLOT, with its volume
   ("SD:/disks/x.dsk", "USB:/x.dsk"), or "" to take out what is there; a disk
   in another drive is moved. A cartridge starts when it goes in, and the
   machine is switched off and on when it comes out, as in the menu. 0 if one
   is still being done. Only the caller whose request was accepted may collect
   its result; with TIMEOUT it gives up. */
enum bmadam_media_result {
	BMADAM_MEDIA_PENDING, BMADAM_MEDIA_DONE,
	BMADAM_MEDIA_WRONG_KIND,      /* by its name */
	BMADAM_MEDIA_UNREADABLE,      /* what was there stays in */
	BMADAM_MEDIA_NO_DRIVE,        /* a ColecoVision, or nothing is running */
	BMADAM_MEDIA_UPDATING,        /* the updater has the screen, no ADAM yet */
	BMADAM_MEDIA_TIMED_OUT
};
int bmadam_request_media(int slot, const char *path);
enum bmadam_media_result bmadam_media_request_result(int timeout);

/* What is in SLOT, as above ("" if it's empty). Returns whether the machine
   has it: a ColecoVision has no drives. From any core. */
int bmadam_media_status(int slot, char path[BMADAM_MEDIA_PATH_MAX]);

#ifdef __cplusplus
}
#endif

#endif /* BMADAM_WEB_MEDIA_H_ */
