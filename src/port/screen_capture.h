/*
 * screen_capture.h - PNG captures of the ADAM's picture (screen_capture.c).
 *
 * From BMAtariST. The request functions for the web UI are from BMA800XL's
 * screen_capture_request.h.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_SCREEN_CAPTURE_H_
#define BMADAM_SCREEN_CAPTURE_H_

/* "000001-name.png", with the cartridge's or the disk's name (screen_capture.c). */
#define BMADAM_CAPTURE_NUMBER_WIDTH 6
#define BMADAM_CAPTURE_NUMBER_MAX 999999U
#define BMADAM_CAPTURE_LABEL_MAX 40
#define BMADAM_CAPTURE_FILENAME_MAX \
	(BMADAM_CAPTURE_NUMBER_WIDTH + 1 + BMADAM_CAPTURE_LABEL_MAX + 4)

#ifdef __cplusplus
extern "C" {
#endif

/* The key (Shift+F12): a capture before the next frame. */
void bmadam_capture_key(void);
/* Between frames, and while a menu waits: takes the captures asked for. */
void bmadam_do_captures(void);
/* The updater has the screen: the web UI's fail. */
void bmadam_refuse_captures(void);

/* For the web UI, which runs on another core. Only the caller whose request
   was accepted (not 0) may collect its result; with TIMEOUT it gives up. */
enum bmadam_capture_result {
	BMADAM_CAPTURE_PENDING, BMADAM_CAPTURE_SAVED,
	BMADAM_CAPTURE_FAILED, BMADAM_CAPTURE_TIMED_OUT
};
int bmadam_request_screen_capture(void);
enum bmadam_capture_result
bmadam_screen_capture_result(char name[BMADAM_CAPTURE_FILENAME_MAX], int timeout);

/* For other numbered files (printer.c): one more than the highest number in
   FOLDER, or 0 if it can't be read; and the name of what is running. */
unsigned bmadam_next_file_number(const char *folder);
void bmadam_media_label(char label[BMADAM_CAPTURE_LABEL_MAX]);

#ifdef __cplusplus
}
#endif

#endif
