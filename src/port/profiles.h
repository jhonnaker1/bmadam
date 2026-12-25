/*
 * profiles.h - profiles: more than one ADAM or ColecoVision on the card (profiles.c).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_PROFILES_H_
#define BMADAM_PROFILES_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PROFILE_MAIN "main"
#define PROFILE_ID_MAX 32
#define PROFILE_NAME_MAX 32
#define PROFILES_MAX 64

struct bmadam_profile {
	char id[PROFILE_ID_MAX + 1];      /* its folder in profiles/, or "main" */
	char name[PROFILE_NAME_MAX + 1];
};

/* The settings, in place of host_option() and the others (host.h): the
   machine's own are the running profile's, all the others the card's
   bmadam.cfg's. */
const char *bmadam_option(const char *name, const char *default_value);
/* Changes a setting and saves it. FALSE if it can't be. */
int bmadam_option_save(const char *name, const char *value);

/* At boot, before any of the settings are used: the profile to start with. */
void bmadam_profiles_start(void);
/* Something to tell about it ("" if not): the one chosen couldn't be used. */
const char *bmadam_profiles_message(void);

const struct bmadam_profile *bmadam_profile_running(void);
/* Main, then the others by name. Returns how many. */
int bmadam_profiles_list(struct bmadam_profile list[PROFILES_MAX]);

/* Each FALSE if it can't be done, with the reason in WHY. */

/* The machine starts again as profile ID, now and at every power-on. */
int bmadam_profile_switch(const char *id, char *why, size_t size);
/* A new profile with the settings as they are, which the machine goes on
   running as. */
int bmadam_profile_create(const char *name, char *why, size_t size);
int bmadam_profile_rename(const char *id, const char *name, char *why, size_t size);
int bmadam_profile_delete(const char *id, char *why, size_t size);

/* ---- For the web UI, on its core --------------------------------------------- */

enum bmadam_profile_job {
	PROFILE_JOB_LIST,      /* answers in JSON, file names as FatFs has them */
	/* A is the profile's id (its name, to make one), B the new name. */
	PROFILE_JOB_SWITCH, PROFILE_JOB_CREATE, PROFILE_JOB_RENAME, PROFILE_JOB_DELETE
};
/* Asks the emulator for it: FALSE if an earlier one isn't finished. */
int bmadam_profile_request(enum bmadam_profile_job job, const char *a, const char *b);
/* 0 until it is done, then the HTTP status, with the answer in *TEXT until
   bmadam_profile_release(). TIMEOUT: gives up, 504 if it isn't done (there
   is nothing to release then). */
int bmadam_profile_result(const char **text, int timeout);
void bmadam_profile_release(void);

/* For the emulator, between frames: does what was asked for. With a menu open
   only the list, and what else there is waits for it to close; while the
   updater has the screen it is refused. */
enum bmadam_profile_when { PROFILES_PLAYING, PROFILES_IN_MENU, PROFILES_UPDATING };
void bmadam_do_profile_request(enum bmadam_profile_when when);
/* One is waiting that the menu has to close for. */
int bmadam_profile_request_pending(void);

#ifdef __cplusplus
}
#endif

#endif /* BMADAM_PROFILES_H_ */
