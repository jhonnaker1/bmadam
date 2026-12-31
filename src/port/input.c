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
 *                         '#', Start 1 (most games start with a keypad key).
 *                         As a Super Action Controller (super_action1= and
 *                         super_action2=), X and Y are its third and fourth
 *                         buttons
 *   GPIO joystick 1 or 2  a joystick wired to the GPIO header (its fire
 *                         button the left one)
 *
 * The PC's keyboard can be hand controller 1 instead of the ADAM's
 * keyboard: the arrow keys, Space or Left Ctrl the left button, Left Alt or
 * Left Shift the right one, Z and X a Super Action Controller's third and
 * fourth, the digits the keypad, '-' its '*' and '=' its '#'. It is on a ColecoVision, which has no keyboard, and on an ADAM
 * running a cartridge (after its game reset); F11 switches otherwise. On
 * the ADAM's keyboard, the digits, '-' and '=' still press hand controller
 * 1's keypad keys as well (the ADAM's Super Games ask for them), and the
 * numeric keypad is always its keypad (* and - '*', / and + '#').
 *
 * The USB mouse can be a spinner (mouse=): a steering wheel, a Super Action
 * Controller's speed roller, or the roller controller. Its buttons are then
 * that hand controller's as well. So can a gamepad (pad_spinner=): its stick, or its
 * D-pad if it has none.
 *
 * Shift+F12 takes a screen capture (screen_capture.c), and Shift+F11 switches
 * the display between the ADAM's screen and its 80-column unit's (h19.c).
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
#include "snapshots.h"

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
static int super_action[2] = {-1, -1};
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

int bmadam_super_action(int n)
{
	if (n < 0 || n > 1)
		return FALSE;
	if (super_action[n] < 0)
		super_action[n] = bmadam_setting_on(n ? "super_action2" : "super_action1", FALSE);
	return super_action[n];
}

void bmadam_set_super_action(int n, int on)
{
	if (n < 0 || n > 1)
		return;
	super_action[n] = on != 0;
	bmadam_save_setting(n ? "super_action2" : "super_action1", on ? "1" : "0");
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

/* ---- The mouse as a spinner --------------------------------------------------- */

static const char *const mouse_names[MOUSE_USES] = {
	"Not Used", "Steering Wheel", "Spinner 1", "Spinner 2", "Roller Controller"
};
static const char *const mouse_values[MOUSE_USES] = {
	"none", "wheel", "spinner1", "spinner2", "roller"
};
static const char *const speed_values[MOUSE_SPEEDS] = {"slow", "normal", "fast"};
/* How far the mouse moves for a step. */
static const int mouse_counts[MOUSE_SPEEDS] = {8, 4, 2};

static int mouse_use = -1, mouse_speed = -1, mouse_reverse = -1;
static int mouse_rest[2];      /* less than a step, for the next frame */
static int mouse_buttons;

/* A gamepad's: pushed all the way, steps in a hundred frames. */
static const int pad_steps[MOUSE_SPEEDS] = {100, 200, 400};
static int pad_use = -1, pad_speed = -1;
static long pad_rest[2];

static int choice(const char *name, const char *const *values, int n, int default_value)
{
	const char *value = bmadam_option(name, values[default_value]);
	int i;
	for (i = 0; i < n; i++)
		if (strcmp(value, values[i]) == 0)
			return i;
	return default_value;
}

const char *bmadam_mouse_use_name(int use)
{
	return use >= 0 && use < MOUSE_USES ? mouse_names[use] : "";
}

int bmadam_mouse_use(void)
{
	if (mouse_use < 0)
		mouse_use = choice("mouse", mouse_values, MOUSE_USES, MOUSE_NONE);
	return mouse_use;
}

void bmadam_set_mouse_use(int use)
{
	if (use < 0 || use >= MOUSE_USES)
		return;
	mouse_use = use;
	bmadam_save_setting("mouse", mouse_values[use]);
}

int bmadam_mouse_speed(void)
{
	if (mouse_speed < 0)
		mouse_speed = choice("mouse_speed", speed_values, MOUSE_SPEEDS, 1);
	return mouse_speed;
}

void bmadam_set_mouse_speed(int speed)
{
	if (speed < 0 || speed >= MOUSE_SPEEDS)
		return;
	mouse_speed = speed;
	bmadam_save_setting("mouse_speed", speed_values[speed]);
}

int bmadam_mouse_reverse(void)
{
	if (mouse_reverse < 0)
		mouse_reverse = bmadam_setting_on("mouse_reverse", FALSE);
	return mouse_reverse;
}

void bmadam_set_mouse_reverse(int on)
{
	mouse_reverse = on != 0;
	bmadam_save_setting("mouse_reverse", on ? "1" : "0");
}

static const char *const pad_names[PADSPIN_USES] = {
	"Not Used", "Steering Wheel", "Spinner", "Roller Controller"
};
static const char *const pad_values[PADSPIN_USES] = {"none", "wheel", "spinner", "roller"};

const char *bmadam_pad_spinner_name(int use)
{
	return use >= 0 && use < PADSPIN_USES ? pad_names[use] : "";
}

int bmadam_pad_spinner(void)
{
	if (pad_use < 0)
		pad_use = choice("pad_spinner", pad_values, PADSPIN_USES, PADSPIN_NONE);
	return pad_use;
}

void bmadam_set_pad_spinner(int use)
{
	if (use < 0 || use >= PADSPIN_USES)
		return;
	pad_use = use;
	pad_rest[0] = pad_rest[1] = 0;
	bmadam_save_setting("pad_spinner", pad_values[use]);
}

int bmadam_pad_speed(void)
{
	if (pad_speed < 0)
		pad_speed = choice("pad_speed", speed_values, MOUSE_SPEEDS, 1);
	return pad_speed;
}

void bmadam_set_pad_speed(int speed)
{
	if (speed < 0 || speed >= MOUSE_SPEEDS)
		return;
	pad_speed = speed;
	bmadam_save_setting("pad_speed", speed_values[speed]);
}

/* The mouse moved BY counts: turns hand controller N's spinner. */
static void turn(int n, int by)
{
	int counts = mouse_counts[bmadam_mouse_speed()], steps;
	mouse_rest[n] += bmadam_mouse_reverse() ? -by : by;
	steps = mouse_rest[n] / counts;
	mouse_rest[n] -= steps * counts;
	if (steps != 0)
		adam_spinner(n, steps);
}

#define PUSH_MAX   32767
#define PUSH_REST  5000          /* the stick is let go */

/* A frame with a stick pushed BY, up to PUSH_MAX either way: turns hand controller N's
   spinner. */
static void pad_turn(int n, long by)
{
	const long one = 100L * (PUSH_MAX - PUSH_REST);
	long steps, much = by < 0 ? -by : by;
	if (much <= PUSH_REST) {
		pad_rest[n] = 0;
		return;
	}
	much = (much - PUSH_REST) * pad_steps[bmadam_pad_speed()];
	pad_rest[n] += (by < 0) != (bmadam_mouse_reverse() != 0) ? -much : much;
	steps = pad_rest[n] / one;
	pad_rest[n] -= steps * one;
	if (steps != 0)
		adam_spinner(n, (int) steps);
}

/* Hand controller N's gamepad turns its spinner, if it is to: takes that out of STATE
   (HOST_PAD_*) and the stick (AX, AY), and returns what is left for the hand
   controller. */
static int pad_as_spinner(int n, int state, int *ax, int *ay)
{
	int use = bmadam_pad_spinner();
	long x, y;
	if (use == PADSPIN_NONE || (use != PADSPIN_OWN && n != 0))
		return state;
	if (*ax >= 0) {
		/* The D-pad stays the hand controller's; STATE has the stick's directions
		   as well. */
		x = *ax - 32768L;
		y = *ay - 32768L;
		if (*ax < STICK_LOW)
			state &= ~HOST_PAD_LEFT;
		if (*ax > STICK_HIGH)
			state &= ~HOST_PAD_RIGHT;
		if (*ay < STICK_LOW)
			state &= ~HOST_PAD_UP;
		if (*ay > STICK_HIGH)
			state &= ~HOST_PAD_DOWN;
		*ax = *ay = -1;
	} else {
		x = state & HOST_PAD_LEFT ? -PUSH_MAX : state & HOST_PAD_RIGHT ? PUSH_MAX : 0;
		y = state & HOST_PAD_UP ? -PUSH_MAX : state & HOST_PAD_DOWN ? PUSH_MAX : 0;
		state &= ~(HOST_PAD_LEFT | HOST_PAD_RIGHT);
		if (use == PADSPIN_ROLLER)
			state &= ~(HOST_PAD_UP | HOST_PAD_DOWN);
	}
	/* The directions are the mouse's. */
	pad_turn(n, -x);
	if (use == PADSPIN_ROLLER)
		pad_turn(1, y);
	return state;
}

void bmadam_drop_mouse(void)
{
	int dx, dy, buttons;
	host_mouse_read(&dx, &dy, &buttons);
	mouse_rest[0] = mouse_rest[1] = 0;
}

static void mouse(void)
{
	int dx = 0, dy = 0, use = bmadam_mouse_use();
	/* Read even when it isn't used, or all of it would come at once later. */
	if (!host_mouse_read(&dx, &dy, &mouse_buttons))
		mouse_buttons = 0;
	switch (use) {
	/* Counting down is to the right in Turbo, Victory and Slither, and
	   counting up is down in Slither. */
	case MOUSE_WHEEL:
	case MOUSE_SPINNER1: turn(0, -dx); break;
	case MOUSE_SPINNER2: turn(1, -dx); break;
	case MOUSE_ROLLER: turn(0, -dx); turn(1, dy); break;
	default: mouse_buttons = 0; break;
	}
}

void bmadam_reload_joysticks(void)
{
	int n;
	sources[0] = sources[1] = keyboard_controller = -1;
	super_action[0] = super_action[1] = -1;
	mouse_use = mouse_speed = mouse_reverse = -1;
	mouse_rest[0] = mouse_rest[1] = 0;
	pad_use = pad_speed = -1;
	pad_rest[0] = pad_rest[1] = 0;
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
	if (bmadam_super_action(0)) {
		if (host_key_down(USAGE_Z))
			bits |= HAND_FIRE_3;
		if (host_key_down(USAGE_X))
			bits |= HAND_FIRE_4;
	}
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

/* The digits on the main keyboard, typed on the ADAM: games loaded from a
   disk or data pack ask for a number on the keypad, and don't read the
   keyboard, so for them a digit is the keypad's key too. Programs that do
   read it would get the digit twice, as many read the keypad as well
   (SmartWriter, SmartLOGO). Which one it is shows in a frame: a program that
   reads the keyboard takes the key at once. One that has taken keys can
   still be busy (SmartWriter printing), so it gets a second. */
#define DIGIT_WAIT 4             /* frames for a program to take the key */
#define DIGIT_HOLD 6             /* at least so long on the keypad */
#define DIGIT_BUSY 60

static int digit = -1, digit_usage;
static unsigned digit_since, keys_read;
static int program_reads_keys;

void bmadam_new_program(void)
{
	program_reads_keys = FALSE;
	keys_read = adam_keys_read();
	digit = -1;
}

static void digit_typed(int usage)
{
	digit = keypad_key(usage, TRUE);
	digit_usage = usage;
	digit_since = adam_frames();
}

/* The digit typed, when it is to be the keypad's key, or -1. */
static int digit_keypad(void)
{
	unsigned frames = adam_frames() - digit_since;
	/* Any key it takes shows that it reads the keyboard. */
	if (adam_keys_read() != keys_read) {
		keys_read = adam_keys_read();
		program_reads_keys = TRUE;
		digit = -1;
	}
	if (digit < 0)
		return -1;
	if (program_reads_keys) {
		if (frames < DIGIT_BUSY)
			return -1;
		program_reads_keys = FALSE;
		digit_since += DIGIT_BUSY - DIGIT_WAIT;
		frames = DIGIT_WAIT;
	}
	if (frames < DIGIT_WAIT)
		return -1;
	if (frames >= DIGIT_WAIT + DIGIT_HOLD && !host_key_down(digit_usage)) {
		digit = -1;
		return -1;
	}
	return digit;
}

/* A worn key can press twice: again within this time of being let go, which
   no finger does. */
#define BOUNCE_SECONDS 0.025

static int presses, bounces;
static double longest_held, shortest_gap = 1.0;

static int bounced(int usage, int pressed)
{
	static double pressed_at[256], let_go[256];
	double now = host_time(), gap;
	if (usage < 0 || usage > 255)
		return FALSE;
	if (!pressed) {
		let_go[usage] = now;
		if (pressed_at[usage] > 0.0 && now - pressed_at[usage] > longest_held)
			longest_held = now - pressed_at[usage];
		pressed_at[usage] = 0.0;   /* the menu can take the next press */
		return FALSE;
	}
	pressed_at[usage] = now;
	presses++;
	gap = now - let_go[usage];
	if (let_go[usage] > 0.0 && gap < shortest_gap)
		shortest_gap = gap;
	return let_go[usage] > 0.0 && gap < BOUNCE_SECONDS;
}

/* When keys bounced, for a report of keys that come twice: how many keys and
   how long, never which. A worn key has gaps shorter than a finger's (about 50 ms); one
   whose release is missed is held for long. */
void bmadam_log_keys(void)
{
	static int repeats_logged;
	static double next;
	int repeats = bmadam_key_repeats();
	if (bounces == 0 || host_time() < next)
		return;
	printf("Keyboard: %d presses, %d of them ignored (a key bounced), %d repeats of held keys; "
	       "longest held %.0f ms", presses, bounces, repeats - repeats_logged,
	       longest_held * 1000.0);
	if (shortest_gap < 1.0)
		printf(", shortest time to the same key again %.0f ms", shortest_gap * 1000.0);
	printf("\n");
	repeats_logged = repeats;
	presses = bounces = 0;
	longest_held = 0.0;
	shortest_gap = 1.0;
	next = host_time() + 10.0;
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
			/* Shift+F12: a screen capture; Ctrl+F12: a snapshot. */
			if (pressed && (host_key_down(USAGE_LSHIFT) || host_key_down(USAGE_RSHIFT)))
				bmadam_capture_key();
			else if (pressed && (host_key_down(USAGE_LCTRL) || host_key_down(USAGE_RCTRL)))
				bmadam_snapshot_key();
			else if (pressed)
				menu_requested = TRUE;
			continue;
		}
		/* Shift+F11: the 80-column unit's screen, or the ADAM's. */
		if (usage == KEY_SWITCH && (host_key_down(USAGE_LSHIFT) || host_key_down(USAGE_RSHIFT))) {
			if (pressed && bmadam_columns80() != COLUMNS80_NONE && !bmadam_colecovision()) {
				adam_show_columns80(!adam_showing_columns80());
				osd_notify(adam_showing_columns80() ? "The 80-column screen (Shift+F11)"
				                                    : "The ADAM's screen (Shift+F11)");
			}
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
		if (as_controller)
			continue;
		if (bounced(usage, pressed)) {
			bounces++;
			continue;
		}
		if (pressed && keypad_key(usage, TRUE) >= 0)
			digit_typed(usage);
		bmadam_key(usage, pressed);
	}
	if (!as_controller)
		bmadam_key_repeat();
}

/* ---- Gamepads and joysticks ------------------------------------------------- */

static int pad_last_menu[HOST_PADS];

/* What hand controller N's source and the keyboard have pressed: HAND_*
   bits, and the keypad's key in *KEYPAD (-1: none). */
static int controller(int n, int *keypad_key)
{
	int source = bmadam_joystick_source(n), bits = 0, keypad = -1;
	if (source == JOY_PAD1 || source == JOY_PAD2) {
		int pad = source - JOY_PAD1;
		int state = host_pad_state(pad), ax = host_pad_axis(pad, 0), ay = host_pad_axis(pad, 1);
		if (state < 0)
			state = 0;
		if (pad_last_menu[pad])
			state &= ~(HOST_PAD_SELECT | HOST_PAD_START);
		state = pad_as_spinner(n, state, &ax, &ay);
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
		if (bmadam_super_action(n)) {
			if (state & HOST_PAD_X)
				bits |= HAND_FIRE_3;
			if (state & HOST_PAD_Y)
				bits |= HAND_FIRE_4;
			state &= ~(HOST_PAD_X | HOST_PAD_Y);
		}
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
	/* The mouse's buttons, on the hand controller it is on. */
	if (n == (bmadam_mouse_use() == MOUSE_SPINNER2)) {
		if (mouse_buttons & 1)
			bits |= HAND_FIRE_L;
		if (mouse_buttons & 2)
			bits |= HAND_FIRE_R;
	}
	if (n == 0) {
		int as_controller = bmadam_keyboard_is_controller();
		int k = key_keypad(as_controller);
		if (k < 0 && !as_controller)
			k = digit_keypad();
		if (as_controller)
			bits |= key_bits();
		if (k >= 0)
			keypad = k;
	}
	*keypad_key = keypad;
	return bits;
}

static void pads(void)
{
	int pad, bits[2], keypad[2];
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
	bits[0] = controller(0, &keypad[0]);
	bits[1] = controller(1, &keypad[1]);
	/* The steering wheel has only its pedal (the left button), so games for
	   it have the second hand controller's keypad and stick (Turbo's gears):
	   one keyboard or gamepad is both. */
	if (bmadam_mouse_use() == MOUSE_WHEEL || bmadam_pad_spinner() == PADSPIN_WHEEL) {
		bits[1] |= bits[0] & ~(HAND_FIRE_L | HAND_FIRE_R);
		bits[0] &= HAND_FIRE_L | HAND_FIRE_R;
		if (keypad[1] < 0)
			keypad[1] = keypad[0];
		keypad[0] = -1;
	}
	adam_controller(0, bits[0], keypad[0]);
	adam_controller(1, bits[1], keypad[1]);
}

int bmadam_read_input(void)
{
	int r;
	keyboard();
	mouse();
	pads();
	r = menu_requested;
	menu_requested = FALSE;
	return r;
}
