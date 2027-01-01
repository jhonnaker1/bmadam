/*
 * script.c - script=FILE: keys, clicks and screenshots from a text file, to
 * test the whole program. A line is one of:
 *
 *   wait SECONDS        key NAME        down NAME      up NAME
 *   type TEXT           rightclick      click          drop FILE
 *   shot FILE.bmp       mouse DX DY     pad INPUT VALUE
 *   quit
 *
 * NAME is SDL's name for the key ("F12", "Return", "Left"). INPUT is a button
 * (0-9) or x or y of a gamepad that SDL doesn't know, plugged in by the first "pad". They go in as SDL
 * events, by the same way as the computer's own.
 *
 * Copyright (C) 2026 The BMAdam developers
 * GPL-3.0-or-later; see LICENSE.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "script.h"

static FILE *script;
static Uint64 next_ns;
static const char *typing;
static char line[1100], shot[1024];
static SDL_Scancode held, held_shift;

void script_start(const char *path)
{
	script = fopen(path, "r");
	if (script == NULL)
		printf("script: cannot open %s\n", path);
}

static void send_key(SDL_Scancode code, int down)
{
	SDL_Event e;
	SDL_zero(e);
	e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	e.key.scancode = code;
	e.key.down = down != 0;
	SDL_PushEvent(&e);
}

static void send_click(int button)
{
	SDL_Event e;
	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	e.button.button = (Uint8) button;
	e.button.down = true;
	SDL_PushEvent(&e);
	e.type = SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.down = false;
	SDL_PushEvent(&e);
}

static void set_pad(const char *input, int value)
{
	static SDL_Joystick *pad;
	if (pad == NULL) {
		SDL_VirtualJoystickDesc d;
		SDL_INIT_INTERFACE(&d);
		d.type = SDL_JOYSTICK_TYPE_UNKNOWN;
		d.vendor_id = 0x081f;
		d.product_id = 0xe401;
		d.naxes = 2;
		d.nbuttons = 10;
		d.name = "Script's gamepad";
		pad = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&d));
	}
	if (pad == NULL)
		printf("script: no gamepad: %s\n", SDL_GetError());
	else if (input[0] == 'x' || input[0] == 'y')
		SDL_SetJoystickVirtualAxis(pad, input[0] == 'y', (Sint16) value);
	else
		SDL_SetJoystickVirtualButton(pad, atoi(input), value != 0);
}

static void rest(double seconds)
{
	next_ns = SDL_GetTicksNS() + (Uint64) (seconds * 1e9);
}

static void press(SDL_Scancode code)
{
	send_key(code, 1);
	held = code;
	rest(0.07);
}

void script_step(void)
{
	char *arg;
	if (script == NULL || shot[0] || SDL_GetTicksNS() < next_ns)
		return;
	if (held) {
		send_key(held, 0);
		if (held_shift)
			send_key(held_shift, 0);
		held = held_shift = 0;
		rest(0.07);
		return;
	}
	if (typing != NULL && *typing) {
		SDL_Keymod mod = 0;
		SDL_Scancode code = SDL_GetScancodeFromKey((SDL_Keycode) (unsigned char) *typing++, &mod);
		if (mod & SDL_KMOD_SHIFT)
			send_key(held_shift = SDL_SCANCODE_LSHIFT, 1);
		if (code)
			press(code);
		return;
	}
	typing = NULL;
	if (fgets(line, sizeof line, script) == NULL) {
		fclose(script);
		script = NULL;
		return;
	}
	line[strcspn(line, "\r\n")] = '\0';
	arg = strchr(line, ' ');
	if (arg != NULL)
		*arg++ = '\0';
	else
		arg = line + strlen(line);
	if (line[0] == '\0' || line[0] == '#')
		return;
	if (strcmp(line, "wait") == 0)
		rest(atof(arg));
	else if (strcmp(line, "key") == 0 && SDL_GetScancodeFromName(arg))
		press(SDL_GetScancodeFromName(arg));
	else if (strcmp(line, "down") == 0 || strcmp(line, "up") == 0)
		send_key(SDL_GetScancodeFromName(arg), line[0] == 'd');
	else if (strcmp(line, "type") == 0)
		typing = arg;
	else if (strcmp(line, "rightclick") == 0)
		send_click(SDL_BUTTON_RIGHT);
	else if (strcmp(line, "click") == 0)
		send_click(SDL_BUTTON_LEFT);
	else if (strcmp(line, "pad") == 0) {
		char *value = strchr(arg, ' ');
		set_pad(arg, value != NULL ? atoi(value) : 0);
	} else if (strcmp(line, "mouse") == 0) {
		SDL_Event e;
		SDL_zero(e);
		e.type = SDL_EVENT_MOUSE_MOTION;
		sscanf(arg, "%f %f", &e.motion.xrel, &e.motion.yrel);
		SDL_PushEvent(&e);
	} else if (strcmp(line, "drop") == 0) {
		SDL_Event e;
		static char path[1024];
		SDL_strlcpy(path, arg, sizeof path);
		SDL_zero(e);
		e.type = SDL_EVENT_DROP_FILE;
		e.drop.data = path;
		SDL_PushEvent(&e);
	} else if (strcmp(line, "shot") == 0)
		SDL_strlcpy(shot, arg, sizeof shot);
	else if (strcmp(line, "quit") == 0) {
		SDL_Event e;
		SDL_zero(e);
		e.type = SDL_EVENT_QUIT;
		SDL_PushEvent(&e);
	} else
		printf("script: what is \"%s %s\"?\n", line, arg);
}

/* Before the picture is shown: the window as it will be. */
void script_take_shot(SDL_Renderer *renderer)
{
	SDL_Surface *s;
	if (!shot[0])
		return;
	s = SDL_RenderReadPixels(renderer, NULL);
	if (s == NULL || !SDL_SaveBMP(s, shot))
		printf("script: no screenshot %s: %s\n", shot, SDL_GetError());
	SDL_DestroySurface(s);
	shot[0] = '\0';
}
