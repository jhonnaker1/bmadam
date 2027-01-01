/*
 * host_sdl.c - OpenAdam, BMAdam on a desktop: src/host.h on SDL3.
 *
 * adamcore and the port (src/port: the main loop, the F12 menu, the on-screen
 * display, the add-ons) are the Pi's own; this file gives them a window,
 * sound, the keyboard, gamepads and the mouse through SDL3, in place of the
 * Circle kernel (src/kernel.cpp).
 *
 * The emulator runs on the main thread, as SDL wants on macOS, and owns the
 * loop as it does on the Pi: SDL's events are taken whenever the emulator
 * calls in (each frame, and while it waits).
 *
 * The "SD card" is a folder: Documents/OpenAdam by default, or root=FOLDER
 * on the command line, holding roms/, disks/, datapacks/, cartridges/ and
 * so on as the Pi's card does, and openadam.cfg. Settings can be given on the
 * command line as in cmdline.txt (name=value); the menu's changes go to
 * openadam.cfg and win over them. A cartridge, disk or data pack dropped on
 * the window, or named on the command line, is put in and started.
 *
 * From BMApple3's desktop app (src/desktop/host_sdl.c there).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600   /* WSAPoll() */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <direct.h>
typedef SOCKET sock_t;
#define sock_close closesocket
#define poll WSAPoll
#define isatty _isatty
#include <io.h>
#else
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
typedef int sock_t;
#define sock_close close
#endif

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <miniz.h>

#include "../host.h"
#include "../port/bmadam.h"
#include "../port/osd.h"
#include "script.h"
#include "icon/icon64.h"

/* From src/port/platform.c */
extern void bmadam_main(void);
void emu_autostart_interrupt(const char *path);

#define APP_NAME BMADAM_NAME

static char **saved_argv;

/* Windows' paths with / (the port's file browser and card paths use it;
   Windows takes either) */
static void forward_slashes(char *path)
{
#ifdef _WIN32
	for (; *path; path++)
		if (*path == '\\')
			*path = '/';
#else
	(void) path;
#endif
}

static void pump(void);

/* ---- Options ---------------------------------------------------------------- */

/* name=value from the command line, then the menu's (openadam.cfg). */
#define MAX_OPTS 128
#define VALUE_SIZE 512         /* as the port's own (profiles.c) */
static char arg_name[MAX_OPTS][32], arg_value[MAX_OPTS][VALUE_SIZE];
static int n_args;
static char set_name[MAX_OPTS][32], set_value[MAX_OPTS][VALUE_SIZE];
static int n_set;
static char root_dir[1024];
static char cfg_path[1100];

static void setting_changed(const char *name);

static int find(char names[][32], int n, const char *name)
{
	int i;
	for (i = 0; i < n; i++)
		if (strcmp(names[i], name) == 0)
			return i;
	return -1;
}

int host_option_set(const char *name, const char *value)
{
	int i = find(set_name, n_set, name);
	if (i < 0) {
		if (n_set == MAX_OPTS)
			return 0;
		i = n_set++;
		SDL_strlcpy(set_name[i], name, sizeof set_name[i]);
	}
	SDL_strlcpy(set_value[i], value, sizeof set_value[i]);
	setting_changed(name);
	return 1;
}

int host_options_save(void)
{
	FILE *f = fopen(cfg_path, "w");
	int i;
	if (f == NULL)
		return 0;
	for (i = 0; i < n_set; i++)
		fprintf(f, "%s=%s\n", set_name[i], set_value[i]);
	return fclose(f) == 0;
}

static void load_settings(void)
{
	char line[VALUE_SIZE + 64];
	FILE *f = fopen(cfg_path, "r");
	if (f == NULL)
		return;
	while (fgets(line, sizeof line, f)) {
		char *eq = strchr(line, '=');
		if (line[0] == '#' || eq == NULL)
			continue;
		*eq = '\0';
		eq[1 + strcspn(eq + 1, "\r\n")] = '\0';
		host_option_set(line, eq + 1);
	}
	fclose(f);
}

const char *host_option(const char *name, const char *default_value)
{
	static char ret[8][VALUE_SIZE];
	static int slot;
	const char *v = NULL;
	int i;
	if (strcmp(name, "root") == 0)
		return root_dir;
	if ((i = find(arg_name, n_args, name)) >= 0)
		v = arg_value[i];
	if ((i = find(set_name, n_set, name)) >= 0)
		v = set_value[i];
	if (v == NULL)
		return default_value;
	slot = (slot + 1) % 8;
	SDL_strlcpy(ret[slot], v, sizeof ret[slot]);
	return ret[slot];
}

int host_option_int(const char *name, int default_value)
{
	const char *v = host_option(name, NULL);
	return v ? atoi(v) : default_value;
}

double host_option_double(const char *name, double default_value)
{
	const char *v = host_option(name, NULL);
	return v ? atof(v) : default_value;
}

/* ---- Time ----------------------------------------------------------------- */

double host_time(void)
{
	return (double) SDL_GetTicksNS() / 1e9;
}

void host_sleep_us(unsigned us)
{
	pump();
	SDL_DelayPrecise((Uint64) us * 1000);
}

void host_yield(void)
{
	pump();
}

/* ---- Video ---------------------------------------------------------------- */

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static uint16_t *fb;
static int fb_w, fb_h;
static SDL_FRect view = {0, 0, 640, 460};
static double present_due;
static double view_aspect = 4.0 / 3.0;
static int fullscreen;
static int vsync;
static int mouse_for_machine = 1;

/* Sharp, even pixels, or smoothed ones. */
static void set_scaling(void)
{
	if (texture == NULL)
		return;
	if (bmadam_setting_on("smooth", 0) || !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_PIXELART))
		SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
}

static void setting_changed(const char *name)
{
	if (strcmp(name, "smooth") == 0)
		set_scaling();
}

static void show_fullscreen(int on);

int host_video_init(int width, int height, uint16_t **pixels, int *pitch)
{
	window = SDL_CreateWindow(APP_NAME " - F12 or a right-click opens the menu", 1120, 840, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
	if (window == NULL) {
		printf("%s: no window: %s\n", APP_NAME, SDL_GetError());
		return -1;
	}
	SDL_SetWindowMinimumSize(window, 320, 240);
#ifndef __APPLE__
	/* the Mac's comes from the app bundle */
	{
		SDL_Surface *icon = SDL_CreateSurfaceFrom(64, 64, SDL_PIXELFORMAT_ABGR8888,
		                                          (void *) icon64, 64 * 4);
		if (icon != NULL) {
			SDL_SetWindowIcon(window, icon);
			SDL_DestroySurface(icon);
		}
	}
#endif
	renderer = SDL_CreateRenderer(window, NULL);
	if (renderer == NULL) {
		printf("%s: no renderer: %s\n", APP_NAME, SDL_GetError());
		return -1;
	}
	/* Each picture shown at the display's refresh: without it a window
	   can tear (Wine shows it; full screen would). The emulator still keeps
	   to its own clock when the display isn't a 60 Hz one; vsync=off
	   turns it off. */
	{
		const char *mode = host_option("vsync", "auto");
		vsync = strcmp(mode, "off") != 0 && strcmp(mode, "0") != 0;
	}
	if (!SDL_SetRenderVSync(renderer, vsync ? 1 : 0))
		vsync = 0;
	printf("%s: drawing with %s (%s)%s\n", APP_NAME, SDL_GetRendererName(renderer),
	       SDL_GetCurrentVideoDriver(), vsync ? ", each picture at the display's refresh" : "");
	texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
	                            width, height);
	if (texture == NULL) {
		printf("%s: no texture: %s\n", APP_NAME, SDL_GetError());
		return -1;
	}
	set_scaling();
	if (bmadam_setting_on("fullscreen", 0))
		show_fullscreen(1);
	fb_w = width;
	fb_h = height;
	fb = SDL_calloc((size_t) width * height, 2);
	if (fb == NULL)
		return -1;
	*pixels = fb;
	*pitch = width * 2;
	return 0;
}

void host_video_set_view(int x, int y, int w, int h, double aspect)
{
	view.x = (float) x;
	view.y = (float) y;
	view.w = (float) w;
	view.h = (float) h;
	view_aspect = aspect > 0.1 ? aspect : (double) w / h;
}

static void draw(void)
{
	int ww, wh;
	SDL_FRect dst;
	SDL_UpdateTexture(texture, NULL, fb, fb_w * 2);
	SDL_GetRenderOutputSize(renderer, &ww, &wh);
	/* the largest picture of the view's aspect that fits */
	if ((double) ww / wh > view_aspect) {
		dst.h = (float) wh;
		dst.w = (float) (wh * view_aspect);
	} else {
		dst.w = (float) ww;
		dst.h = (float) (ww / view_aspect);
	}
	dst.x = (ww - dst.w) / 2;
	dst.y = (wh - dst.h) / 2;
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	SDL_RenderTexture(renderer, texture, &view, &dst);
	script_take_shot(renderer);
	SDL_RenderPresent(renderer);
}

/* The refresh rate of the display that the window is on, 0 where it isn't known. */
double host_display_rate(void)
{
	const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
	return mode != NULL ? mode->refresh_rate : 0.0;
}

/* Until the display's next refresh, which SDL_RenderPresent() waits for. It doesn't always
   (the window is hidden, the display is a fast one, or vsync=off), so a clock has the last
   word: never more than 60 a second, with two pictures in hand for those that queue. */
void host_video_present(int wait_vsync)
{
	const double period = 0.999 / 60.0;
	double now, ahead = vsync ? 2 * period : 0.0;
	pump();
	draw();
	now = host_time();
	if (!wait_vsync) {
		present_due = now;
		return;
	}
	present_due += period;
	if (present_due < now)
		present_due = now;
	else if (present_due > now + ahead)
		SDL_DelayPrecise((Uint64) ((present_due - now - ahead) * 1e9));
}

/* ---- Sound ---------------------------------------------------------------- */

static SDL_AudioStream *stream;
static int snd_channels = 1;
static unsigned snd_capacity;   /* frames */

unsigned host_sound_open(unsigned freq, int channels, unsigned latency_frames)
{
	SDL_AudioSpec spec;
	spec.format = SDL_AUDIO_S16;
	spec.channels = channels;
	spec.freq = (int) freq;
	stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
	if (stream == NULL) {
		printf("%s: no sound: %s\n", APP_NAME, SDL_GetError());
		return 0;
	}
	snd_channels = channels;
	snd_capacity = (unsigned) ((unsigned long) latency_frames * freq / 44100);
	SDL_ResumeAudioStreamDevice(stream);
	return freq;
}

void host_sound_close(void)
{
	if (stream != NULL)
		SDL_DestroyAudioStream(stream);
	stream = NULL;
}

unsigned host_sound_free_frames(void)
{
	int queued;
	unsigned frames;
	if (stream == NULL)
		return 0;
	queued = SDL_GetAudioStreamQueued(stream);
	frames = queued < 0 ? 0 : (unsigned) queued / (2u * snd_channels);
	return frames >= snd_capacity ? 0 : snd_capacity - frames;
}

unsigned host_sound_min_buffer_ms(void)
{
	return 0;
}

void host_sound_write(const int16_t *samples, unsigned frames)
{
	if (stream != NULL)
		SDL_PutAudioStreamData(stream, samples, (int) (frames * 2 * snd_channels));
}

/* ---- Input ---------------------------------------------------------------- */

#define QSIZE 1024
static int q_usage[QSIZE], q_pressed[QSIZE];
static int q_head, q_tail;
static unsigned char key_state[256];
static float mouse_dx, mouse_dy;
static int mouse_buttons;

static void push_key(int usage, int pressed)
{
	int next = (q_head + 1) % QSIZE;
	if (next == q_tail)
		return;
	q_usage[q_head] = usage;
	q_pressed[q_head] = pressed;
	q_head = next;
}

int host_key_event(int *usage, int *pressed)
{
	pump();
	if (q_tail == q_head)
		return 0;
	*usage = q_usage[q_tail];
	*pressed = q_pressed[q_tail];
	key_state[*usage & 0xff] = (unsigned char) *pressed;
	q_tail = (q_tail + 1) % QSIZE;
	return 1;
}

int host_key_down(int usage)
{
	return key_state[usage & 0xff];
}

unsigned host_key_modifiers(void)
{
	unsigned m = 0;
	int i;
	for (i = 0; i < 8; i++)
		if (key_state[0xe0 + i])
			m |= 1u << i;
	return m;
}

/* Keys held when the window loses the keyboard are let go. */
static void release_all_keys(void)
{
	int u;
	for (u = 0; u < 256; u++)
		if (key_state[u])
			push_key(u, 0);
}

/* A gamepad that SDL knows the layout of, or else any other with a stick or D-pad and
   buttons, which is read as BMAdam on the Pi reads it. */
static SDL_Gamepad *pads[HOST_PADS];
static SDL_Joystick *plain_pads[HOST_PADS];

static SDL_JoystickID pad_id(int i)
{
	return pads[i] != NULL ? SDL_GetGamepadID(pads[i])
	       : plain_pads[i] != NULL ? SDL_GetJoystickID(plain_pads[i]) : 0;
}

static void pad_added(SDL_JoystickID id)
{
	SDL_Joystick *stick;
	int i;
	for (i = 0; i < HOST_PADS; i++)
		if (pad_id(i) == id)
			return;
	for (i = 0; i < HOST_PADS && pad_id(i) != 0; i++)
		;
	if (i == HOST_PADS)
		return;
	if (SDL_IsGamepad(id)) {
		pads[i] = SDL_OpenGamepad(id);
	} else {
		stick = SDL_OpenJoystick(id);
		if (stick == NULL)
			return;
		if (SDL_GetNumJoystickButtons(stick) < 1
		    || (SDL_GetNumJoystickAxes(stick) < 2 && SDL_GetNumJoystickHats(stick) < 1)) {
			SDL_CloseJoystick(stick);       /* a sensor, or the like */
			return;
		}
		plain_pads[i] = stick;
	}
	if (pad_id(i) != 0)
		printf("%s: gamepad %d is %s (%04x:%04x)%s\n", APP_NAME, i + 1,
		       SDL_GetJoystickNameForID(id), SDL_GetJoystickVendorForID(id),
		       SDL_GetJoystickProductForID(id), pads[i] ? "" : ", with the usual layout");
}

static void pad_removed(SDL_JoystickID id)
{
	int i;
	for (i = 0; i < HOST_PADS; i++)
		if (pad_id(i) == id) {
			if (pads[i] != NULL)
				SDL_CloseGamepad(pads[i]);
			if (plain_pads[i] != NULL)
				SDL_CloseJoystick(plain_pads[i]);
			pads[i] = NULL;
			plain_pads[i] = NULL;
		}
}

/* The left stick as the D-pad, too. */
static int pad_stick(int pad)
{
	int x = host_pad_axis(pad, 0), y = host_pad_axis(pad, 1), bits = 0;
	if (x >= 0 && x < 16384)
		bits |= HOST_PAD_LEFT;
	else if (x > 49151)
		bits |= HOST_PAD_RIGHT;
	if (y >= 0 && y < 16384)
		bits |= HOST_PAD_UP;
	else if (y > 49151)
		bits |= HOST_PAD_DOWN;
	return bits;
}

/* The layout that suits most cheap USB gamepads, as in the Pi's kernel.cpp. */
static int plain_pad_state(int pad)
{
	static const int layout[13] = {
		HOST_PAD_A, HOST_PAD_B, HOST_PAD_X, HOST_PAD_Y, HOST_PAD_L, HOST_PAD_R,
		HOST_PAD_L, HOST_PAD_R, HOST_PAD_SELECT, HOST_PAD_START, 0, 0, HOST_PAD_HOME
	};
	SDL_Joystick *stick = plain_pads[pad];
	Uint8 hat = SDL_GetJoystickHat(stick, 0);
	int i, bits = pad_stick(pad);
	for (i = 0; i < 13; i++)
		if (SDL_GetJoystickButton(stick, i))
			bits |= layout[i];
	if (hat & SDL_HAT_UP)
		bits |= HOST_PAD_UP;
	if (hat & SDL_HAT_DOWN)
		bits |= HOST_PAD_DOWN;
	if (hat & SDL_HAT_LEFT)
		bits |= HOST_PAD_LEFT;
	if (hat & SDL_HAT_RIGHT)
		bits |= HOST_PAD_RIGHT;
	return bits;
}

int host_pad_state(int pad)
{
	static const struct { SDL_GamepadButton b; int bit; } map[] = {
		{SDL_GAMEPAD_BUTTON_SOUTH, HOST_PAD_A},
		{SDL_GAMEPAD_BUTTON_EAST, HOST_PAD_B},
		{SDL_GAMEPAD_BUTTON_WEST, HOST_PAD_X},
		{SDL_GAMEPAD_BUTTON_NORTH, HOST_PAD_Y},
		{SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, HOST_PAD_L},
		{SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, HOST_PAD_R},
		{SDL_GAMEPAD_BUTTON_BACK, HOST_PAD_SELECT},
		{SDL_GAMEPAD_BUTTON_START, HOST_PAD_START},
		{SDL_GAMEPAD_BUTTON_GUIDE, HOST_PAD_HOME},
		{SDL_GAMEPAD_BUTTON_DPAD_UP, HOST_PAD_UP},
		{SDL_GAMEPAD_BUTTON_DPAD_DOWN, HOST_PAD_DOWN},
		{SDL_GAMEPAD_BUTTON_DPAD_LEFT, HOST_PAD_LEFT},
		{SDL_GAMEPAD_BUTTON_DPAD_RIGHT, HOST_PAD_RIGHT},
	};
	unsigned i;
	int bits;
	if (pad < 0 || pad >= HOST_PADS || pad_id(pad) == 0)
		return -1;
	if (plain_pads[pad] != NULL)
		return plain_pad_state(pad);
	bits = pad_stick(pad);
	for (i = 0; i < sizeof map / sizeof map[0]; i++)
		if (SDL_GetGamepadButton(pads[pad], map[i].b))
			bits |= map[i].bit;
	return bits;
}

int host_pad_axis(int pad, int axis)
{
	if (pad < 0 || pad >= HOST_PADS || pad_id(pad) == 0 || axis < 0 || axis > 1)
		return -1;
	if (plain_pads[pad] != NULL)
		return SDL_GetNumJoystickAxes(plain_pads[pad]) < 2 ? -1
		       : SDL_GetJoystickAxis(plain_pads[pad], axis) + 32768;
	return SDL_GetGamepadAxis(pads[pad], axis ? SDL_GAMEPAD_AXIS_LEFTY : SDL_GAMEPAD_AXIS_LEFTX)
	       + 32768;
}

/* As a spinner the mouse is kept in the window, from a click in it until the menu
   opens or another window comes to the front: only then does it turn anything. */
static int mouse_wanted;

static void keep_mouse(void)
{
	int keep = mouse_wanted && mouse_for_machine && bmadam_mouse_use() != MOUSE_NONE;
	if (window == NULL || keep == (int) SDL_GetWindowRelativeMouseMode(window))
		return;
	SDL_SetWindowRelativeMouseMode(window, keep);
	mouse_dx = mouse_dy = mouse_buttons = 0;
	if (keep)
		osd_notify("Mouse steers: F12 frees it");
}

void host_mouse_for_machine(int on)
{
	mouse_for_machine = on;
	keep_mouse();
}

int host_mouse_read(int *dx, int *dy, int *buttons)
{
	if (window == NULL || !SDL_GetWindowRelativeMouseMode(window))
		return 0;
	*dx = (int) mouse_dx;
	*dy = (int) mouse_dy;
	*buttons = mouse_buttons;
	mouse_dx -= *dx;          /* less than a count, for the next time */
	mouse_dy -= *dy;
	return 1;
}

int host_gpio_joystick(int port)
{
	(void) port;
	return 0;
}

/* No USB sticks: the computer's own folders are in the file dialog. */
unsigned host_usb_stick(int n)
{
	(void) n;
	return 0;
}

const char *host_usb_root(int n)
{
	(void) n;
	return NULL;
}

/* ---- Events ----------------------------------------------------------------- */

static void show_fullscreen(int on)
{
	fullscreen = on;
	SDL_SetWindowFullscreen(window, on);
	if (on)
		SDL_HideCursor();
	else
		SDL_ShowCursor();
}

int host_fullscreen(void)
{
	return fullscreen;
}

void host_set_fullscreen(int on)
{
	show_fullscreen(on);
	host_option_set("fullscreen", on ? "1" : "0");
	host_options_save();
}

static void pump(void)
{
	SDL_Event e;
	script_step();
	while (SDL_PollEvent(&e)) {
		switch (e.type) {
		case SDL_EVENT_QUIT:
			/* the disks are written back, then host_power_off() */
			bmadam_request_power(1);
			break;
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
			if (e.key.repeat)
				break;
			/* Alt+Enter (Cmd+Enter on a Mac): full screen. (F11 is the
			   machine's: the keyboard as hand controller 1.) */
			if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_RETURN
			    && (e.key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI))) {
				host_set_fullscreen(!fullscreen);
				break;
			}
			/* Cmd (Windows') and a key is the computer's */
			if (e.type == SDL_EVENT_KEY_DOWN && (e.key.mod & SDL_KMOD_GUI))
				break;
			/* SDL's scancodes are the USB HID usages the core takes */
			if (e.key.scancode > 0 && e.key.scancode < 256)
				push_key((int) e.key.scancode, e.type == SDL_EVENT_KEY_DOWN);
			break;
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			release_all_keys();
			mouse_wanted = 0;
			keep_mouse();
			break;
		case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
		case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
			/* the Mac's green button too */
			fullscreen = e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
			if (fullscreen)
				SDL_HideCursor();
			else
				SDL_ShowCursor();
			break;
		case SDL_EVENT_MOUSE_MOTION:
			mouse_dx += e.motion.xrel;
			mouse_dy += e.motion.yrel;
			break;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP: {
			int bit = e.button.button == SDL_BUTTON_LEFT ? 1
			        : e.button.button == SDL_BUTTON_RIGHT ? 2
			        : e.button.button == SDL_BUTTON_MIDDLE ? 4 : 0;
			if (!SDL_GetWindowRelativeMouseMode(window)) {
				/* a right-click is F12; a click gives the mouse to a game */
				if (e.button.down && bit == 2) {
					push_key(SDL_SCANCODE_F12, 1);
					push_key(SDL_SCANCODE_F12, 0);
				} else if (e.button.down && bit == 1) {
					mouse_wanted = 1;
					keep_mouse();
				}
				break;
			}
			if (e.button.down)
				mouse_buttons |= bit;
			else
				mouse_buttons &= ~bit;
			break;
		}
		case SDL_EVENT_JOYSTICK_ADDED:
			pad_added(e.jdevice.which);
			break;
		case SDL_EVENT_JOYSTICK_REMOVED:
			pad_removed(e.jdevice.which);
			break;
		case SDL_EVENT_DROP_FILE:
			if (e.drop.data != NULL) {
				char path[1024];
				SDL_strlcpy(path, e.drop.data, sizeof path);
				forward_slashes(path);
				emu_autostart_interrupt(path);
			}
			break;
		default:
			break;
		}
	}
}

#ifdef _WIN32
int compat_rename(const char *from, const char *to)
{
	return SDL_RenamePath(from, to) ? 0 : -1;       /* replaces TO */
}
#endif

/* ---- Files ------------------------------------------------------------------ */

struct dialog {
	volatile int done;
	char path[1024];
};

static void SDLCALL dialog_done(void *userdata, const char *const *files, int filter)
{
	struct dialog *d = userdata;
	(void) filter;
	d->path[0] = '\0';
	if (files != NULL && files[0] != NULL)
		SDL_strlcpy(d->path, files[0], sizeof d->path);
	d->done = 1;
}

int host_choose_file(const char *title, char *dir, unsigned dir_size,
                     const char *const exts[], char *path, unsigned path_size)
{
	static char pattern[256];
	SDL_DialogFileFilter filter[2];
	SDL_PropertiesID props = SDL_CreateProperties();
	struct dialog d;
	char start[1024];
	int i;
	pattern[0] = '\0';
	for (i = 0; exts != NULL && exts[i] != NULL; i++) {
		if (i)
			SDL_strlcat(pattern, ";", sizeof pattern);
		SDL_strlcat(pattern, exts[i], sizeof pattern);
	}
	filter[0].name = title;
	filter[0].pattern = pattern[0] ? pattern : "*";
	filter[1].name = "All files";
	filter[1].pattern = "*";
	SDL_strlcpy(start, dir, sizeof start);
#ifdef _WIN32
	for (i = 0; start[i]; i++)
		if (start[i] == '/')
			start[i] = '\\';
#endif
	SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, filter);
	/* "All files" only where filters are a choice (macOS shows the
	   files of all of them at once) */
#ifdef __APPLE__
	SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 1);
#else
	SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 2);
#endif
	SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, window);
	SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, start);
	SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title);
	d.done = 0;
	d.path[0] = '\0';
	release_all_keys();
	SDL_ShowCursor();
	SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFILE, dialog_done, &d, props);
	/* the dialog's answer comes with the events (or from another thread) */
	while (!d.done) {
		SDL_PumpEvents();
		SDL_Delay(10);
	}
	if (fullscreen)
		SDL_HideCursor();
	SDL_DestroyProperties(props);
	if (d.path[0] == '\0')
		return 0;
	forward_slashes(d.path);
	SDL_strlcpy(path, d.path, path_size);
	SDL_strlcpy(dir, d.path, dir_size);
	{
		char *slash = strrchr(dir, '/');
		if (slash != NULL)
			slash[1] = '\0';
	}
	return 1;
}

/* The ROMs in MAME's zips in the roms folder (adam.zip, coleco.zip): those that aren't
   there yet are taken out, under their own names, as the Pi wants them. A zip can have other
   versions of the machine in folders, so what is at its top goes first. */
static void unpack_zip(const char *zip_path, const char *roms)
{
	mz_zip_archive zip;
	mz_uint i, n;
	int folders;
	memset(&zip, 0, sizeof zip);
	if (!mz_zip_reader_init_file(&zip, zip_path, 0))
		return;
	n = mz_zip_reader_get_num_files(&zip);
	for (folders = 0; folders < 2; folders++)
		for (i = 0; i < n; i++) {
			mz_zip_archive_file_stat st;
			const char *slash, *name;
			char out[1200];
			if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory
			    || st.m_uncomp_size > 65536)
				continue;
			slash = strrchr(st.m_filename, '/');
			name = slash ? slash + 1 : st.m_filename;
			if ((slash != NULL) != folders || !bmadam_rom_known(name))
				continue;
			snprintf(out, sizeof out, "%s/%s", roms, name);
			if (SDL_GetPathInfo(out, NULL))
				continue;
			if (mz_zip_reader_extract_to_file(&zip, i, out, 0))
				printf("%s: %s from %s\n", APP_NAME, name, zip_path);
		}
	mz_zip_reader_end(&zip);
}

static SDL_EnumerationResult SDLCALL found_zip(void *roms, const char *dir, const char *name)
{
	size_t n = strlen(name);
	if (n > 4 && SDL_strcasecmp(name + n - 4, ".zip") == 0) {
		char path[1200];
		snprintf(path, sizeof path, "%s%s", dir, name);
		unpack_zip(path, roms);
	}
	return SDL_ENUM_CONTINUE;
}

static void unpack_rom_zips(void)
{
	char roms[1100];
	snprintf(roms, sizeof roms, "%s/roms", root_dir);
	SDL_EnumerateDirectory(roms, found_zip, roms);
	bmadam_roms_search_again();
}

/* Without its ROMs OpenAdam asks for them: MAME's zips, or the ROMs one by one. They
   are copied into the roms folder. */
static void ask_for_roms(void)
{
	static const char *const exts[] = {"zip", "rom", "bin", "u2", "u22", "a2", "col", NULL};
	static const SDL_MessageBoxButtonData buttons[] = {
		{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Choose File..."},
		{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Later"},
	};
	char dir[1024];
	const char *start = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS), *said = "";
	SDL_strlcpy(dir, start ? start : root_dir, sizeof dir);
	for (;;) {
		SDL_MessageBoxData box;
		char text[2000], path[1024], dest[2200];
		const char *name, *missing = bmadam_roms_missing(bmadam_colecovision());
		int button = 0;
		size_t len;
		if (missing[0] == '\0')
			return;
		snprintf(text, sizeof text,
		         "%s%s.\n\nColeco's ROMs can't come with OpenAdam. Choose MAME's adam.zip and "
		         "coleco.zip, or the files OS7.ROM, EOS.ROM and WRITER.ROM, one at a time. "
		         "They are copied to\n%s/roms", said, missing, root_dir);
		memset(&box, 0, sizeof box);
		box.flags = SDL_MESSAGEBOX_INFORMATION;
		box.title = "OpenAdam Needs the ADAM's ROMs";
		box.message = text;
		box.numbuttons = 2;
		box.buttons = buttons;
		if (!SDL_ShowMessageBox(&box, &button) || button != 1)
			return;
		if (!host_choose_file("The ADAM's ROMs", dir, sizeof dir, exts, path, sizeof path))
			return;
		name = strrchr(path, '/');
		name = name ? name + 1 : path;
		len = strlen(name);
		if (!(len > 4 && SDL_strcasecmp(name + len - 4, ".zip") == 0) && !bmadam_rom_known(name)) {
			said = "That file isn't one of them by its name.\n\n";
			continue;
		}
		said = "";
		snprintf(dest, sizeof dest, "%s/roms/%s", root_dir, name);
		if (strcmp(path, dest) != 0 && !SDL_CopyFile(path, dest)) {
			printf("%s: cannot copy %s: %s\n", APP_NAME, path, SDL_GetError());
			said = "That file can't be copied.\n\n";
		}
		unpack_rom_zips();
		if (said[0] == '\0' && strcmp(missing, bmadam_roms_missing(bmadam_colecovision())) == 0)
			said = "That didn't have what is missing.\n\n";
	}
}

/* ---- System ----------------------------------------------------------------- */

static void shut_down(void)
{
	host_sound_close();
	SDL_Quit();
}

void host_power_off(void)
{
	shut_down();
	exit(0);
}

/* "Reboot": the program starts again. */
void host_reboot(void)
{
	shut_down();
#ifdef _WIN32
	{
		SDL_Process *p = SDL_CreateProcess((const char *const *) saved_argv, false);
		if (p != NULL)
			SDL_DestroyProcess(p);
	}
#else
	execv(saved_argv[0], saved_argv);
#endif
	exit(0);
}

int host_network_address(char *address, unsigned size)
{
	(void) address;
	(void) size;
	return 0;   /* no web UI on the desktop */
}

void host_network_status(char *text, unsigned size)
{
	snprintf(text, size, "This computer's");
}

struct background {
	void (*fn)(void *);
	void *arg;
};

static int background_thread(void *p)
{
	struct background job = *(struct background *) p;
	SDL_free(p);
	job.fn(job.arg);
	return 0;
}

int host_run_in_background(void (*fn)(void *arg), void *arg)
{
	struct background *job = SDL_malloc(sizeof *job);
	SDL_Thread *thread;
	if (job == NULL)
		return 0;
	job->fn = fn;
	job->arg = arg;
	thread = SDL_CreateThread(background_thread, "background", job);
	if (thread == NULL) {
		SDL_free(job);
		return 0;
	}
	SDL_DetachThread(thread);
	return 1;
}

/* TCP connections: the computer's own sockets; a connection is the socket. */
static void set_nonblocking(sock_t fd)
{
#ifdef _WIN32
	u_long on = 1;
	ioctlsocket(fd, FIONBIO, &on);
#else
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
#endif
#ifdef SO_NOSIGPIPE
	{
		int one = 1;
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
	}
#endif
}

static int would_block(void)
{
#ifdef _WIN32
	int e = WSAGetLastError();
	return e == WSAEWOULDBLOCK || e == WSAEINTR;
#else
	return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}

int host_tcp_connect(const char *host, const char *port)
{
	struct addrinfo hints, *info = NULL;
	sock_t fd;
	memset(&hints, 0, sizeof hints);
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(host, port, &hints, &info) != 0 || info == NULL)
		return -2;
	fd = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
	if (fd != (sock_t) -1 && connect(fd, info->ai_addr, (int) info->ai_addrlen) < 0) {
		sock_close(fd);
		fd = (sock_t) -1;
	}
	freeaddrinfo(info);
	if (fd == (sock_t) -1)
		return -1;
	set_nonblocking(fd);
	return (int) fd;
}

/* FujiNet-PC's connection comes in here: only from this computer, so no firewall asks. */
static sock_t listen_fd = (sock_t) -1;
static int listen_port;

int host_tcp_listen(int port)
{
	struct sockaddr_in a;
#ifndef _WIN32
	int one = 1;
#endif
	if (port <= 0 || port > 65535)
		return 0;
	if (listen_fd != (sock_t) -1) {
		if (port == listen_port)
			return 1;
		sock_close(listen_fd);
	}
	listen_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (listen_fd == (sock_t) -1)
		return 0;
#ifndef _WIN32      /* on Windows it would share the port with another program */
	setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons((unsigned short) port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(listen_fd, (struct sockaddr *) &a, sizeof a) < 0 || listen(listen_fd, 1) < 0) {
		printf("%s: can't listen on port %d\n", APP_NAME, port);
		sock_close(listen_fd);
		listen_fd = (sock_t) -1;
		return 0;
	}
	set_nonblocking(listen_fd);
	listen_port = port;
	return 1;
}

int host_tcp_accept(void)
{
	sock_t c;
	int one = 1;
	if (listen_fd == (sock_t) -1)
		return -1;
	c = accept(listen_fd, NULL, NULL);
	if (c == (sock_t) -1)
		return -1;
	set_nonblocking(c);
	/* AdamNet's packets are small: each goes at once. */
	setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char *) &one, sizeof one);
	return (int) c;
}

int host_tcp_wait(int connection, unsigned ms)
{
	struct pollfd p;
	char byte;
	int n;
	memset(&p, 0, sizeof p);
	p.fd = (sock_t) connection;
	p.events = POLLIN;
	n = poll(&p, 1, (int) ms);
	if (n < 0)
		return would_block() ? 0 : -1;
	if (n == 0)
		return 0;
	n = (int) recv((sock_t) connection, &byte, 1, MSG_PEEK);
	return n > 0 ? 1 : n < 0 && would_block() ? 0 : -1;
}

/* The computer sends again by itself, and closes them when OpenAdam ends. */
void host_tcp_set_min_resend(int connection, unsigned ms)
{
	(void) connection;
	(void) ms;
}

void host_tcp_close_all(void)
{
}

int host_tcp_recv(int connection, void *buffer, unsigned size)
{
	long got = recv((sock_t) connection, buffer, size, 0);
	if (got > 0)
		return (int) got;
	if (got < 0 && would_block())
		return 0;
	return -1;
}

int host_tcp_send(int connection, const void *buffer, unsigned size)
{
	long sent;
	if (size == 0)
		return 0;
#ifdef MSG_NOSIGNAL
	sent = send((sock_t) connection, buffer, size, MSG_NOSIGNAL);
#else
	sent = send((sock_t) connection, buffer, size, 0);
#endif
	if (sent >= 0)
		return (int) sent;
	return would_block() ? 0 : -1;
}

void host_tcp_close(int connection)
{
	if (connection >= 0)
		sock_close((sock_t) connection);
}

int host_wifi_scan(struct host_wifi_ap *aps, int max)
{
	(void) aps;
	(void) max;
	return -1;
}

const char *host_model_name(void)
{
	static char name[64];
	snprintf(name, sizeof name, "%s (SDL %d.%d.%d)", SDL_GetPlatform(),
	         SDL_VERSIONNUM_MAJOR(SDL_GetVersion()), SDL_VERSIONNUM_MINOR(SDL_GetVersion()),
	         SDL_VERSIONNUM_MICRO(SDL_GetVersion()));
	return name;
}

void host_display_size(int *width, int *height)
{
	const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
	*width = mode ? mode->w : 1920;
	*height = mode ? mode->h : 1080;
}

int host_display_match_rate(double fps)
{
	(void) fps;
	return 0;
}

int host_display_resolution_choice(void)
{
	return 0;
}

/* The computer's own clock, always set. */
enum host_clock_state host_clock_status(int *minute, unsigned *retry)
{
	unsigned seconds = 0;
	host_clock_local(&seconds);
	*minute = (int) (seconds / 60 % 1440);
	*retry = 0;
	return HOST_CLOCK_IDLE;
}

int host_clock_local(unsigned *seconds)
{
	SDL_Time now;
	SDL_DateTime t;
	if (!SDL_GetCurrentTime(&now) || !SDL_TimeToDateTime(now, &t, true))
		return 0;
	*seconds = (unsigned) (now / SDL_NS_PER_SECOND + t.utc_offset);
	return 1;
}

void host_clock_sync(void)
{
}

/* ---- Log -------------------------------------------------------------------- */

/* What the port prints goes to openadam.log in OpenAdam's folder, this run's only,
   unless it was started from a terminal, which then shows it
   (enable_logging=file or off choose). */
static int log_destination = HOST_LOG_OFF;

void host_log(const char *message)
{
	printf("%s\n", message);
}

int host_log_destination(void)
{
	return log_destination;
}

int host_set_log_destination(int destination)
{
	char path[1100];
	if (destination != HOST_LOG_FILE || log_destination == HOST_LOG_FILE)
		return destination == log_destination;
	snprintf(path, sizeof path, "%s/openadam.log", root_dir);
	if (freopen(path, "w", stdout) == NULL)
		return 0;
	setvbuf(stdout, NULL, _IOFBF, 8192);   /* platform.c writes it out each second */
	log_destination = destination;
	return 1;
}

static void start_log(void)
{
#ifdef _WIN32
	int terminal = 0;               /* a Windows program with a window has none */
#else
	int terminal = isatty(1);
#endif
	const char *where = host_option("enable_logging", terminal ? "off" : "file");
	time_t now = time(NULL);
	if (strcmp(where, "file") == 0)
		host_set_log_destination(HOST_LOG_FILE);
	printf("%s %s, %s, %s", APP_NAME, BMADAM_VERSION, host_model_name(), ctime(&now));
	printf("%s: the folder is %s\n", APP_NAME, root_dir);
}

/* ---- Start ------------------------------------------------------------------ */

static void make_dir(const char *path)
{
#ifdef _WIN32
	_mkdir(path);
#else
	mkdir(path, 0777);
#endif
}

/* The card's folder: root= on the command line, or Documents/OpenAdam */
static void choose_root(void)
{
	int i = find(arg_name, n_args, "root");
	size_t n;
	if (i >= 0) {
		SDL_strlcpy(root_dir, arg_value[i], sizeof root_dir);
	} else {
		const char *docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
		if (docs == NULL)
			docs = SDL_GetUserFolder(SDL_FOLDER_HOME);
		snprintf(root_dir, sizeof root_dir, "%s%s", docs ? docs : "./", APP_NAME);
	}
	forward_slashes(root_dir);
	n = strlen(root_dir);
	while (n > 1 && (root_dir[n - 1] == '/' || root_dir[n - 1] == '\\'))
		root_dir[--n] = '\0';
	make_dir(root_dir);
	snprintf(cfg_path, sizeof cfg_path, "%s/openadam.cfg", root_dir);
}

int main(int argc, char **argv)
{
	static const char *const folders[] = {
		"roms", "disks", "datapacks", "cartridges", "harddisks", "cheats"
	};
	const char *start = NULL;
	unsigned k;
	int i;
	saved_argv = argv;
	for (i = 1; i < argc; i++) {
		const char *eq = strchr(argv[i], '=');
		if (SDL_GetPathInfo(argv[i], NULL)) {
			start = argv[i];
			continue;
		}
		if (eq == NULL || eq == argv[i] || n_args == MAX_OPTS) {
			fprintf(stderr, "usage: %s [name=value ...] [cartridge, disk or data pack]\n"
			        "       (root=FOLDER: OpenAdam's folder)\n", argv[0]);
			return 1;
		}
		snprintf(arg_name[n_args], sizeof arg_name[0], "%.*s", (int) (eq - argv[i]), argv[i]);
		SDL_strlcpy(arg_value[n_args], eq + 1, sizeof arg_value[0]);
		n_args++;
	}
#ifdef _WIN32
	{
		WSADATA wsa;
		WSAStartup(MAKEWORD(2, 2), &wsa);
	}
#endif
	SDL_SetAppMetadata(APP_NAME, BMADAM_VERSION, "com.github.jhonnaker1.openadam");
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
		fprintf(stderr, "%s: SDL: %s\n", APP_NAME, SDL_GetError());
		return 1;
	}
	choose_root();
	load_settings();
	start_log();
	for (k = 0; k < sizeof folders / sizeof folders[0]; k++) {
		char path[1100];
		snprintf(path, sizeof path, "%s/%s", root_dir, folders[k]);
		make_dir(path);
	}
	unpack_rom_zips();
	if (getenv("OPENADAM_NO_ASK") == NULL)
		ask_for_roms();
	if (start != NULL) {
		char path[1024];
		SDL_strlcpy(path, start, sizeof path);
		forward_slashes(path);
		emu_autostart_interrupt(path);
	}
	if (host_option("script", "")[0] != '\0')
		script_start(host_option("script", ""));
	bmadam_main();
	shut_down();
	return 0;
}
