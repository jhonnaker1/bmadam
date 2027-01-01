/*
 * cheats.c - cheats: numbers kept as they are in a program's memory.
 *
 * A cheat writes a number to a place in memory after every frame: the lives left, say.
 * They are read from the card's cheats folder, from files as RetroArch has them (.cht),
 * lines of   cheat0_desc = "Infinite Lives"   with, after cheat0_:
 *   address   the place: in RetroArch's files counted from the start of the
 *             ColecoVision's 1K of memory, 7000H; from 1024 on, the Z80's address
 *   value     the number; more than 255 fills more than one byte
 *   memory_search_size, address_bit_position, big_endian, repeat_count,
 *   repeat_add_to_address, repeat_add_to_value: as RetroArch has them
 *   cheat_type, handler: only 1 (set it to the value, written by the front end)
 *   cpu_address   BMAdam's own: the Z80's address, whatever it is
 * RetroArch's collection gives each value whole, though its sizes say four bits: the
 * size only counts here where it makes it longer.
 *
 * A file is for a program if it has the same name up to the first bracket, spaces and
 * signs aside: "Slither (USA, Europe).cht" is for "Slither (1983) (Coleco).rom". A place
 * is only right for one version of a game, which those files don't tell. BMAdam's own,
 * "NAME (BMAdam).cht", have the cartridge's check sum, or the disk's name (its check sum
 * changes when a program saves), and are only read for that one.
 *
 * The ADAM's programs keep things anywhere in its own 64K, which is what is searched
 * for them, not a memory expander.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "adam_machine.h"
#include "bmadam.h"
#include "cheats.h"
#include "osd.h"

#if defined(BMADAM_HOST_LIBC) && !defined(BMADAM_DESKTOP)     /* as in machine.c */
FILE *__wrap_fopen(const char *path, const char *mode);
#define fopen __wrap_fopen
#endif

#define FILES_MAX 8
#define CONSOLE_RAM 0x7000      /* the ColecoVision's 1K */
#define CONSOLE_RAM_SIZE 0x400

static struct cheat cheats[CHEATS_MAX];
static int count, unusable;     /* unusable: in the file last read */
static int any_on;

static struct cheat_file {
	char path[600];
	int own;
} files[FILES_MAX];
static int file_count;
static char chosen_file[600];   /* one the user picked */

/* The program: a cartridge or not, and its path ("" for none). */
static int program_cart;
static char program_path[600], program_name[256];
static unsigned program_resets;

/* ---- The search ---- */

static uint8_t candidate[0x10000], before[0x10000];
static int left, searching;

/* ---- The program ---- */

static void copy(char *out, size_t size, const char *text)
{
	snprintf(out, size, "%s", text);
}

static void count_on(void)
{
	int i;
	any_on = FALSE;
	for (i = 0; i < count; i++)
		any_on |= cheats[i].on;
}

/* Sees whether another one runs. Disks can be changed while a program runs, so the
   one that counts is what the ADAM last started with. */
static void check_program(void)
{
	int cart = adam_is_colecovision() || adam_game_mode(), i;
	int started = adam_starts() != program_resets;
	const char *path = program_path, *base, *dot;
	program_resets = adam_starts();
	if (cart) {
		path = adam_cartridge_path();
	} else if (started || program_cart) {
		path = "";
		for (i = 0; i < ADAM_DRIVES && path[0] == '\0'; i++)
			path = adam_media_path(i);
		if (path[0] == '\0')
			path = adam_expansion_rom_path();
	}
	if (cart == program_cart && program_name[0] != '\0' && strcmp(path, program_path) == 0
	    && (cart || !started))
		return;
	if (any_on) {
		printf("BMAdam: cheats off\n");
		osd_notify("The cheats are off again");
	}
	count = file_count = 0;
	any_on = searching = FALSE;
	chosen_file[0] = '\0';
	program_cart = cart;
	if (path != program_path)
		copy(program_path, sizeof program_path, path);
	base = strrchr(program_path, '/');
	copy(program_name, sizeof program_name, base != NULL ? base + 1 : program_path);
	dot = strrchr(program_name, '.');
	if (dot != NULL && dot != program_name)
		program_name[dot - program_name] = '\0';
	if (program_name[0] == '\0')
		copy(program_name, sizeof program_name, cart ? "ColecoVision" : "ADAM");
}

const char *bmadam_cheats_program(void)
{
	check_program();
	return program_name;
}

/* ---- Writing them ---- */

static void write_cheat(const struct cheat *c)
{
	unsigned r, b;
	for (r = 0; r < c->repeat; r++) {
		unsigned at = c->address + r * c->address_step * c->bytes;
		uint32_t value = c->value + r * c->value_step;
		for (b = 0; b < c->bytes; b++) {
			unsigned shift = 8 * (c->big_endian ? c->bytes - 1 - b : b);
			int now = adam_memory(at + b);
			uint8_t v = (uint8_t) (value >> shift);
			if (now < 0)
				continue;
			v = (uint8_t) ((now & ~c->mask) | (v & c->mask));
			if (v != now)
				adam_set_memory(at + b, v);
		}
	}
}

void bmadam_cheats_frame(void)
{
	int i;
	if (!any_on && adam_starts() == program_resets)
		return;
	check_program();
	for (i = 0; any_on && i < count; i++)
		if (cheats[i].on)
			write_cheat(&cheats[i]);
}

/* ---- Reading files ---- */

/* The part of a name that says which program it is, in small letters. */
static void title_of(const char *name, char *out, size_t size)
{
	size_t n = 0;
	for (; *name != '\0' && *name != '(' && *name != '[' && n + 1 < size; name++)
		if (isalnum((unsigned char) *name))
			out[n++] = (char) tolower((unsigned char) *name);
	out[n] = '\0';
}

/* What a file says of one. */
struct entry {
	char name[CHEAT_NAME_MAX];
	uint32_t address, cpu_address, value;
	uint32_t size, type, handler, mask, big, repeat, address_step, value_step;
	int has_address, has_cpu_address, has_value;
};

static uint32_t number(const char *text)
{
	return (uint32_t) strtoul(text, NULL, strncasecmp(text, "0x", 2) == 0 ? 16 : 10);
}

/* Splits   KEY = "VALUE"   in place. */
static int split_line(char *line, char **key, char **value)
{
	char *equals = strchr(line, '='), *end;
	if (equals == NULL)
		return FALSE;
	*equals = '\0';
	for (end = equals; end > line && isspace((unsigned char) end[-1]); end--)
		end[-1] = '\0';
	while (isspace((unsigned char) *line))
		line++;
	*key = line;
	for (*value = equals + 1; isspace((unsigned char) **value); (*value)++)
		;
	for (end = *value + strlen(*value); end > *value && isspace((unsigned char) end[-1]); end--)
		end[-1] = '\0';
	if (**value == '"') {
		(*value)++;
		end = strrchr(*value, '"');
		if (end != NULL)
			*end = '\0';
	}
	return TRUE;
}

static void set_field(struct entry *e, const char *field, const char *value)
{
	const struct {
		const char *name;
		uint32_t *to;
	} fields[] = {
		{"memory_search_size", &e->size}, {"cheat_type", &e->type}, {"handler", &e->handler},
		{"address_bit_position", &e->mask}, {"repeat_count", &e->repeat},
		{"repeat_add_to_address", &e->address_step}, {"repeat_add_to_value", &e->value_step},
	};
	unsigned i;
	if (strcmp(field, "desc") == 0) {
		copy(e->name, sizeof e->name, value);
	} else if (strcmp(field, "address") == 0) {
		e->address = number(value);
		e->has_address = value[0] != '\0';
	} else if (strcmp(field, "cpu_address") == 0) {
		e->cpu_address = number(value);
		e->has_cpu_address = value[0] != '\0';
	} else if (strcmp(field, "value") == 0) {
		e->value = number(value);
		e->has_value = value[0] != '\0';
	} else if (strcmp(field, "big_endian") == 0) {
		e->big = strcmp(value, "true") == 0 || strcmp(value, "1") == 0;
	}
	for (i = 0; i < sizeof fields / sizeof fields[0]; i++)
		if (strcmp(field, fields[i].name) == 0)
			*fields[i].to = number(value);
}

/* Makes a cheat of it, for the program there is. */
static int use_entry(const struct entry *e, struct cheat *c)
{
	uint32_t address = e->address;
	if (!e->has_value || e->type != 1 || e->handler != 1 || (!e->has_address && !e->has_cpu_address))
		return FALSE;
	if (e->has_cpu_address)
		address = e->cpu_address;
	else if (address < CONSOLE_RAM_SIZE) {
		/* The console's memory, which only a cartridge has to itself. */
		if (!program_cart)
			return FALSE;
		address += CONSOLE_RAM;
	}
	if (address > 0xffff)
		return FALSE;
	memset(c, 0, sizeof *c);
	copy(c->name, sizeof c->name, e->name[0] ? e->name : "(no name)");
	c->address = (uint16_t) address;
	c->value = e->value;
	c->bytes = e->size == 5 || e->value > 0xffff ? 4 : e->size == 4 || e->value > 0xff ? 2 : 1;
	c->mask = e->size < 3 && c->bytes == 1 && e->mask != 15 && (e->mask & 0xff) != 0
	          ? (uint8_t) e->mask : 0xff;
	c->big_endian = e->big != 0;
	c->repeat = (uint16_t) (e->repeat < 1 ? 1 : e->repeat > 1024 ? 1024 : e->repeat);
	c->address_step = (uint16_t) e->address_step;
	c->value_step = (uint16_t) e->value_step;
	return TRUE;
}

/* Reads a file's cheats after those there are. Returns how many, or -1 for a file that
   can't be read, or that is another version's. */
static int read_file(const char *path)
{
	static struct entry entries[CHEATS_MAX];
	char line[512], *key, *value;
	int own = FALSE, fits = FALSE, highest = -1, first = count, i;
	FILE *f;
	unusable = 0;
	if (file_count >= FILES_MAX)
		return -1;
	for (i = 0; i < file_count; i++)
		if (strcasecmp(files[i].path, path) == 0)
			return 0;
	f = fopen(path, "rb");
	if (f == NULL)
		return -1;
	for (i = 0; i < CHEATS_MAX; i++) {
		memset(&entries[i], 0, sizeof entries[i]);
		entries[i].size = 3;
		entries[i].type = entries[i].handler = entries[i].repeat = entries[i].address_step = 1;
		entries[i].mask = 15;
	}
	while (fgets(line, sizeof line, f) != NULL) {
		int n, at = 0;
		if (!split_line(line, &key, &value))
			continue;
		if (strcmp(key, "bmadam_cartridge") == 0) {
			own = TRUE;
			fits |= program_cart && number(value) == adam_cartridge_sum();
		} else if (strcmp(key, "bmadam_media") == 0) {
			own = TRUE;
			fits |= !program_cart && strcasecmp(value, program_name) == 0;
		} else if (sscanf(key, "cheat%d_%n", &n, &at) == 1 && at > 0 && n >= 0 && n < CHEATS_MAX) {
			set_field(&entries[n], key + at, value);
			if (n > highest)
				highest = n;
		}
	}
	fclose(f);
	if (own && !fits)
		return -1;
	for (i = 0; i <= highest && count < CHEATS_MAX; i++) {
		if (use_entry(&entries[i], &cheats[count]))
			cheats[count++].file = (uint8_t) file_count;
		else
			unusable++;
	}
	if (count > first || own) {
		files[file_count].own = own;
		copy(files[file_count++].path, sizeof files[0].path, path);
	}
	return count - first;
}

int bmadam_cheats_load(void)
{
	static struct cheat old[CHEATS_MAX];
	char folder[256], path[600], title[128], other[128];
	struct dirent *e;
	int old_count, i, j;
	DIR *d;
	check_program();
	memcpy(old, cheats, sizeof old);
	old_count = count;
	count = file_count = 0;
	title_of(program_name, title, sizeof title);
	bmadam_card_path(folder, sizeof folder, CHEAT_FOLDER, "");
	folder[strlen(folder) - 1] = '\0';
	d = opendir(folder);
	while (d != NULL && (e = readdir(d)) != NULL) {
		const char *dot = strrchr(e->d_name, '.');
		if (dot == NULL || strcasecmp(dot + 1, CHEAT_EXT) != 0 || e->d_name[0] == '.')
			continue;
		title_of(e->d_name, other, sizeof other);
		/* Without a bracket the extension is in it. */
		if (strpbrk(e->d_name, "([") == NULL && strlen(other) >= 3)
			other[strlen(other) - 3] = '\0';
		if ((title[0] == '\0' || strcmp(title, other) != 0)
		    && (strncasecmp(e->d_name, program_name, strlen(program_name)) != 0
		        || strncmp(e->d_name + strlen(program_name), " (", 2) != 0))
			continue;
		bmadam_card_path(path, sizeof path, CHEAT_FOLDER, e->d_name);
		read_file(path);
	}
	if (d != NULL)
		closedir(d);
	if (chosen_file[0] != '\0')
		read_file(chosen_file);
	for (i = 0; i < count; i++)
		for (j = 0; j < old_count; j++)
			if (old[j].on && old[j].address == cheats[i].address && old[j].value == cheats[i].value
			    && strcmp(old[j].name, cheats[i].name) == 0)
				cheats[i].on = TRUE;
	count_on();
	return count;
}

const struct cheat *bmadam_cheat(int i)
{
	return i >= 0 && i < count ? &cheats[i] : NULL;
}

void bmadam_cheat_set(int i, int on)
{
	if (i < 0 || i >= count)
		return;
	cheats[i].on = on != 0;
	count_on();
	printf("BMAdam: cheat %s: %s (%04XH = %u) for %s\n", on ? "on" : "off", cheats[i].name,
	       cheats[i].address, (unsigned) cheats[i].value, program_name);
}

int bmadam_cheats_use_file(const char *path, char *why, size_t why_size)
{
	int n;
	bmadam_cheats_load();
	n = read_file(path);
	if (n > 0) {
		copy(chosen_file, sizeof chosen_file, path);
		return TRUE;
	}
	snprintf(why, why_size, "%s", n < 0 ? "It can't be read, or it is for another version."
	         : unusable > 0 && !program_cart ? "Its cheats are for a cartridge."
	         : unusable > 0 ? BMADAM_NAME " can't use the cheats in it."
	         : "Its cheats are there already, or it has none.");
	return FALSE;
}

/* ---- BMAdam's own files ---- */

int bmadam_cheat_is_own(int i)
{
	return i >= 0 && i < count && files[cheats[i].file].own;
}

/* Writes a file of BMAdam's with the cheats that are from it, or deletes it when there
   are none. */
static int write_own(int file)
{
	const char *path = files[file].path;
	int i, n = 0, ok;
	FILE *f;
	for (i = 0; i < count; i++)
		n += cheats[i].file == file;
	if (n == 0)
		return remove(path) == 0;
	f = fopen(path, "wb");
	if (f == NULL)
		return FALSE;
	fprintf(f, "cheats = \"%d\"\n", n);
	if (program_cart)
		fprintf(f, "bmadam_cartridge = \"0x%08x\"\n", (unsigned) adam_cartridge_sum());
	else
		fprintf(f, "bmadam_media = \"%s\"\n", program_name);
	for (i = n = 0; i < count; i++) {
		const struct cheat *c = &cheats[i];
		int console = program_cart && c->address >= CONSOLE_RAM
		              && c->address < CONSOLE_RAM + CONSOLE_RAM_SIZE;
		if (c->file != file)
			continue;
		fprintf(f, "\ncheat%d_desc = \"%s\"\n", n, c->name);
		fprintf(f, "cheat%d_address = \"%u\"\n", n, c->address - (console ? CONSOLE_RAM : 0u));
		if (!console)
			fprintf(f, "cheat%d_cpu_address = \"0x%04x\"\n", n, c->address);
		fprintf(f, "cheat%d_value = \"%u\"\n", n, (unsigned) c->value);
		fprintf(f, "cheat%d_memory_search_size = \"%d\"\n", n,
		        c->bytes == 4 ? 5 : c->bytes == 2 ? 4 : 3);
		fprintf(f, "cheat%d_cheat_type = \"1\"\ncheat%d_handler = \"1\"\n", n, n);
		fprintf(f, "cheat%d_enable = \"false\"\ncheat%d_big_endian = \"%s\"\n", n, n,
		        c->big_endian ? "true" : "false");
		fprintf(f, "cheat%d_repeat_count = \"%u\"\ncheat%d_repeat_add_to_address = \"%u\"\n", n,
		        c->repeat, n, c->address_step);
		fprintf(f, "cheat%d_repeat_add_to_value = \"%u\"\n", n, c->value_step);
		n++;
	}
	ok = !ferror(f);
	return fclose(f) == 0 && ok;
}

int bmadam_cheat_delete(int i)
{
	int file;
	if (!bmadam_cheat_is_own(i))
		return FALSE;
	file = cheats[i].file;
	memmove(&cheats[i], &cheats[i + 1], (size_t) (count - i - 1) * sizeof cheats[0]);
	count--;
	count_on();
	return write_own(file);
}

/* The file for a new cheat: the one there is, or a new one. -1 for none. */
static int own_file(void)
{
	char name[320], folder[256];
	struct stat st;
	int i;
	for (i = 0; i < file_count; i++)
		if (files[i].own)
			return i;
	if (file_count >= FILES_MAX)
		return -1;
	bmadam_card_path(folder, sizeof folder, CHEAT_FOLDER, "");
	folder[strlen(folder) - 1] = '\0';
	mkdir(folder, 0777);
	snprintf(name, sizeof name, "%s (BMAdam)." CHEAT_EXT, program_name);
	bmadam_card_path(files[file_count].path, sizeof files[0].path, CHEAT_FOLDER, name);
	if (stat(files[file_count].path, &st) == 0) {
		/* Another version's, of the same name. */
		snprintf(name, sizeof name, "%s (%08x) (BMAdam)." CHEAT_EXT, program_name,
		         (unsigned) (program_cart ? adam_cartridge_sum() : 0));
		bmadam_card_path(files[file_count].path, sizeof files[0].path, CHEAT_FOLDER, name);
	}
	files[file_count].own = TRUE;
	return file_count++;
}

int bmadam_cheat_add(const char *name, uint16_t address, int value, char *why, size_t why_size)
{
	struct cheat c = {.address = address, .value = (uint32_t) value & 0xff, .bytes = 1,
	                  .mask = 0xff, .repeat = 1, .address_step = 1, .on = TRUE};
	char *quote;
	int file;
	bmadam_cheats_load();
	file = count < CHEATS_MAX ? own_file() : -1;
	if (file < 0) {
		snprintf(why, why_size, "There are too many cheats for it already.");
		return FALSE;
	}
	copy(c.name, sizeof c.name, name);
	while ((quote = strchr(c.name, '"')) != NULL)
		*quote = '\'';
	c.file = (uint8_t) file;
	cheats[count++] = c;
	if (!write_own(file)) {
		count--;
		snprintf(why, why_size, BMADAM_CANNOT_WRITE);
		return FALSE;
	}
	printf("BMAdam: new cheat in %s\n", files[file].path);
	bmadam_cheat_set(count - 1, TRUE);
	return TRUE;
}

/* ---- The search ---- */

void bmadam_search_start(void)
{
	unsigned a;
	check_program();
	left = 0;
	for (a = 0; a < sizeof candidate; a++) {
		int v = adam_memory(a);
		candidate[a] = v >= 0;
		before[a] = (uint8_t) v;
		left += v >= 0;
	}
	searching = TRUE;
}

int bmadam_search_going(void)
{
	check_program();
	return searching;
}

int bmadam_search_left(void)
{
	return left;
}

/* One less, in binary or in decimal digits (10H to 09H). */
static int one_less(int v, int than)
{
	return v == than - 1 || ((than & 15) == 0 && than > 0 && than <= 0x90 && v == than - 7);
}

static int is_number(int v, int n)
{
	return v == n || (n < 100 && v == n / 10 * 16 + n % 10) || (n < 10 && v == '0' + n);
}

void bmadam_search(enum cheat_search how, int n)
{
	unsigned a;
	left = 0;
	for (a = 0; a < sizeof candidate; a++) {
		int v, was = before[a], keep = FALSE;
		if (!candidate[a])
			continue;
		v = adam_memory(a);
		switch (how) {
		case SEARCH_DOWN_1: keep = one_less(v, was); break;
		case SEARCH_UP_1: keep = one_less(was, v); break;
		case SEARCH_DOWN: keep = v < was; break;
		case SEARCH_UP: keep = v > was; break;
		case SEARCH_SAME: keep = v == was; break;
		case SEARCH_CHANGED: keep = v != was; break;
		case SEARCH_IS: keep = is_number(v, n); break;
		}
		candidate[a] = (uint8_t) (keep && v >= 0);
		before[a] = (uint8_t) v;
		left += candidate[a];
	}
}

int bmadam_search_place(int i, uint16_t *address, int *value)
{
	unsigned a;
	for (a = 0; a < sizeof candidate; a++)
		if (candidate[a] && i-- == 0) {
			*address = (uint16_t) a;
			*value = adam_memory(a);
			return TRUE;
		}
	return FALSE;
}
