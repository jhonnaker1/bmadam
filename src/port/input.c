/*
 * input.c - the keyboard, gamepads and joysticks into the ADAM or
 * ColecoVision, for BMAdam.
 *
 * Once a frame, the keys pressed since go to the ADAM's keyboard
 * (keymap.c), and its two hand controllers are set from what each is set
 * to (joy1= and joy2=):
 *
 *   USB gamepad 1 or 2    the D-pad or left stick, A the left button, B the
 *                         right; X 1 and Y 2 on the keypad, L '*' and R
 *                         '#', Start 1 (most games start with a keypad key)
 *   GPIO joystick 1 or 2  a joystick wired to the GPIO header (its fire
 *                         button the left one)
 *
 * The PC's keyboard can be hand controller 1 instead of the ADAM's
 * keyboard: the arrow keys, Space or Left Ctrl the left button, Left Alt or
 * Left Shift the right one, the digits the keypad, '-' its '*' and '=' its
 * '#'. It is on a ColecoVision, which has no keyboard, and on an ADAM
 * running a cartridge (after its game reset); F11 switches otherwise. On
 * the ADAM's keyboard, the digits, '-' and '=' still press hand controller
 * 1's keypad keys as well (the ADAM's Super Games ask for them), and the
 * numeric keypad is always its keypad (* and - '*', / and + '#').
 *
 * Shift+F12 takes a screen capture (screen_capture.c).
 *
 * F12, the power key, a gamepad's Home button or Select and Start together
 * aren't the machine's: they ask for the menu (or to switch off), which
 * the main loop (platform.c) opens between frames.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <stdio.h>
#include <string.h>

#include "../host.h"
#include "adam_machine.h"
#include "bmadam.h"
#include "osd.h"
#include "profiles.h"
#include "screen_capture.h"

/* Past a quarter of the range a stick counts as a direction. */
#define STICK_LOW  (32768 - 8192)
#define STICK_HIGH (32768 + 8192)

static const char *const source_names[JOY_SOURCES] = {
	"None", "USB Gamepad 1", "USB Gamepad 2", "GPIO Joystick 1", "GPIO Joystick 2"
};
static const char *const source_values[JOY_SOURCES] = {
	"none", "pad1", "pad2", "gpio1", "gpio2"
};

static int sources[2] = {-1, -1};
static int keyboard_controller = -1;

const char *bmadam_joystick_source_name(int source)
{
	return source >= 0 && source < JOY_SOURCES ? source_names[source] : "";
}

int bmadam_joystick_source(int n)
{
	if (n < 0 || n > 1)
		return JOY_NONE;
	if (sources[n] < 0) {
		const char *value = bmadam_option(n ? "joy2" : "joy1", n ? "pad2" : "pad1");
		int s;
		sources[n] = n ? JOY_PAD2 : JOY_PAD1;
		for (s = 0; s < JOY_SOURCES; s++)
			if (strcmp(value, source_values[s]) == 0)
				sources[n] = s;
	}
	return sources[n];
}

void bmadam_set_joystick_source(int n, int source)
{
	if (n < 0 || n > 1 || source < 0 || source >= JOY_SOURCES)
		return;
	sources[n] = source;
	bmadam_save_setting(n ? "joy2" : "joy1", source_values[source]);
}

int bmadam_keyboard_is_controller(void)
{
	if (bmadam_colecovision() || adam_game_mode())
		return TRUE;
	if (keyboard_controller < 0)
		keyboard_controller = bmadam_setting_on("keyboard_controller", FALSE);
	return keyboard_controller;
}

void bmadam_set_keyboard_controller(int on)
{
	keyboard_controller = on != 0;
	bmadam_save_setting("keyboard_controller", on ? "1" : "0");
	bmadam_release_keys();
}

void bmadam_reload_joysticks(void)
{
	int n;
	sources[0] = sources[1] = keyboard_controller = -1;
	for (n = 0; n < 2; n++) {
		bmadam_joystick_source(n);
		adam_controller(n, 0, -1);
	}
}

static int menu_requested;

/* ---- The keyboard as hand controller 1 ---------------------------------------- */

/* The keypad key a PC key is, or -1. NUMBERS: the digits on the main
   keyboard count too. */
static int keypad_key(int usage, int numbers)
{
	if (usage >= USAGE_KP_1 && usage <= USAGE_KP_1 + 8)
		return 1 + usage - USAGE_KP_1;
	switch (usage) {
	case USAGE_KP_0: return 0;
	case USAGE_KP_MULTIPLY: case USAGE_KP_MINUS: return 10;
	case USAGE_KP_DIVIDE: case USAGE_KP_PLUS: return 11;
	}
	if (!numbers)
		return -1;
	if (usage >= USAGE_1 && usage < USAGE_0)
		return 1 + usage - USAGE_1;
	switch (usage) {
	case USAGE_0: return 0;
	case USAGE_MINUS: return 10;
	case USAGE_EQUALS: return 11;
	}
	return -1;
}

static int key_bits(void)
{
	int bits = 0;
	if (host_key_down(USAGE_UP))
		bits |= HAND_UP;
	if (host_key_down(USAGE_RIGHT))
		bits |= HAND_RIGHT;
	if (host_key_down(USAGE_DOWN))
		bits |= HAND_DOWN;
	if (host_key_down(USAGE_LEFT))
		bits |= HAND_LEFT;
	if (host_key_down(USAGE_SPACE) || host_key_down(USAGE_LCTRL))
		bits |= HAND_FIRE_L;
	if (host_key_down(USAGE_LALT) || host_key_down(USAGE_LSHIFT))
		bits |= HAND_FIRE_R;
	return bits;
}

/* The keypad key held on the keyboard, or -1. */
static int key_keypad(int numbers)
{
	int usage;
	for (usage = USAGE_1; usage <= USAGE_KP_PERIOD; usage++)
		if (keypad_key(usage, numbers) >= 0 && host_key_down(usage))
			return keypad_key(usage, numbers);
	return -1;
}

static void keyboard(void)
{
	int usage, pressed, as_controller = bmadam_keyboard_is_controller();
	while (host_key_event(&usage, &pressed)) {
		/* The power key: Shut Down (the Pi 400 sends it for Fn+F10). */
		if (usage == USAGE_POWER) {
			if (pressed)
				bmadam_request_power(1);
			continue;
		}
		if (usage == KEY_MENU) {
			/* Shift+F12: a screen capture. */
			if (pressed && (host_key_down(USAGE_LSHIFT) || host_key_down(USAGE_RSHIFT)))
				bmadam_capture_key();
			else if (pressed)
				menu_requested = TRUE;
			continue;
		}
		if (usage == KEY_SWITCH) {
			if (pressed && !bmadam_colecovision() && !adam_game_mode()) {
				bmadam_set_keyboard_controller(!bmadam_keyboard_is_controller());
				as_controller = bmadam_keyboard_is_controller();
				osd_notify(as_controller ? "The keyboard is hand controller 1 (F11)"
				                         : "The keyboard is the ADAM's (F11)");
			}
			continue;
		}
		/* The numeric keypad is hand controller 1's keypad. */
		if (keypad_key(usage, FALSE) >= 0)
			continue;
		if (!as_controller)
			bmadam_key(usage, pressed);
	}
	if (!as_controller)
		bmadam_key_repeat();
}

/* ---- Gamepads and joysticks ------------------------------------------------- */

static int pad_last_menu[HOST_PADS];

static void controller(int n)
{
	int source = bmadam_joystick_source(n), bits = 0, keypad = -1;
	if (source == JOY_PAD1 || source == JOY_PAD2) {
		int pad = source - JOY_PAD1;
		int state = host_pad_state(pad), ax = host_pad_axis(pad, 0), ay = host_pad_axis(pad, 1);
		if (state < 0)
			state = 0;
		if (pad_last_menu[pad])
			state &= ~(HOST_PAD_SELECT | HOST_PAD_START);
		if ((state & HOST_PAD_LEFT) || (ax >= 0 && ax < STICK_LOW))
			bits |= HAND_LEFT;
		else if ((state & HOST_PAD_RIGHT) || ax > STICK_HIGH)
			bits |= HAND_RIGHT;
		if ((state & HOST_PAD_UP) || (ay >= 0 && ay < STICK_LOW))
			bits |= HAND_UP;
		else if ((state & HOST_PAD_DOWN) || ay > STICK_HIGH)
			bits |= HAND_DOWN;
		if (state & HOST_PAD_A)
			bits |= HAND_FIRE_L;
		if (state & HOST_PAD_B)
			bits |= HAND_FIRE_R;
		if (state & (HOST_PAD_X | HOST_PAD_START))
			keypad = 1;
		else if (state & HOST_PAD_Y)
			keypad = 2;
		else if (state & HOST_PAD_L)
			keypad = 10;
		else if (state & HOST_PAD_R)
			keypad = 11;
	} else if (source == JOY_GPIO1 || source == JOY_GPIO2) {
		int gpio = host_gpio_joystick(source - JOY_GPIO1);
		if (gpio & HOST_JOY_UP)
			bits |= HAND_UP;
		if (gpio & HOST_JOY_DOWN)
			bits |= HAND_DOWN;
		if (gpio & HOST_JOY_LEFT)
			bits |= HAND_LEFT;
		if (gpio & HOST_JOY_RIGHT)
			bits |= HAND_RIGHT;
		if (gpio & HOST_JOY_FIRE)
			bits |= HAND_FIRE_L;
	}
	if (n == 0) {
		int as_controller = bmadam_keyboard_is_controller();
		int k = key_keypad(TRUE);
		if (as_controller)
			bits |= key_bits();
		if (k >= 0)
			keypad = k;
	}
	adam_controller(n, bits, keypad);
}

static void pads(void)
{
	int pad;
	for (pad = 0; pad < HOST_PADS; pad++) {
		int state = host_pad_state(pad), menu;
		if (state < 0)
			state = 0;
		menu = (state & HOST_PAD_HOME)
		       || ((state & HOST_PAD_SELECT) && (state & HOST_PAD_START));
		if (menu && !pad_last_menu[pad])
			menu_requested = TRUE;
		pad_last_menu[pad] = menu;
	}
	controller(0);
	controller(1);
}

int bmadam_read_input(void)
{
	int r;
	keyboard();
	pads();
	r = menu_requested;
	menu_requested = FALSE;
	return r;
}
