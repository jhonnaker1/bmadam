/* script.h - script=FILE, for tests: see script.c.
 * GPL-3.0-or-later; see LICENSE. */
#ifndef SCRIPT_H
#define SCRIPT_H
#include <SDL3/SDL.h>
void script_start(const char *path);
void script_step(void);
void script_take_shot(SDL_Renderer *renderer);
#endif
