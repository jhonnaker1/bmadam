/*
 * snapshot_test.c - the state in a snapshot (src/port/core_state.c, machine.c,
 * h19.c, f18a.c) is all there is: a machine runs, its state is saved, and it goes on.
 * Another, which has run something else meanwhile, takes that state and does the same.
 * Both must end up the same, to the last bit, with the same picture.
 *
 *   snapshot_test OS7 EOS WRITER SPEECH NAME [cv] [f18a] [orphanware|eve] [k=1024]
 *                 [cart=FILE] [disk=FILE] [hard=FILE] [type=TEXT] [spin]
 *                 [frames=N] [more=N]
 *
 * SPEECH is the speech chip's ROM, or "-". The text is typed in after the state is
 * saved ("~" is Return). Run by run_tests.sh, for programs that use each part.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "../../src/port/core_state.c"
#include "../../src/port/machine.c"

#undef fopen
double host_time(void) { return 1.0; }
int host_clock_local(unsigned *seconds) { (void) seconds; return 0; }
FILE *__wrap_fopen(const char *path, const char *mode) { return fopen(path, mode); }

/* adamcore's network (src/port/adamcore_net.c), not used here. */
int net_listen(const char *addr, int port) { (void) addr; (void) port; return -1; }
int net_accept(int fd) { (void) fd; return -1; }
int net_read(int fd, void *buf, int n) { (void) fd; (void) buf; (void) n; return -1; }
int net_wait_readable(int fd, int ms) { (void) fd; (void) ms; return -1; }
void net_sleep_ms(int ms) { (void) ms; }
int net_write(int fd, const void *buf, int n) { (void) fd; (void) buf; (void) n; return -1; }
void net_close(int fd) { (void) fd; }
uint64_t net_now_ms(void) { return 0; }

static uint8_t rom[4][0x8000];
static int spin;
static const char *text = "";

static void load(const char *path, uint8_t *data, size_t size)
{
	FILE *f = fopen(path, "rb");
	if (f == NULL || fread(data, 1, size, f) != size) {
		printf("cannot read %s\n", path);
		exit(2);
	}
	fclose(f);
}

/* N frames, with TEXT typed, a controller that moves and maybe a spinner. */
static void run(int n, const char *type)
{
	int16_t sound[801];
	int i;
	for (i = 0; i < n; i++) {
		if (i % 12 == 0 && *type != '\0') {
			adam_key((uint8_t) (*type == '~' ? 13 : *type));
			type++;
		}
		adam_controller(0, 1 << (i / 20 % 6), i % 90 < 10 ? 1 : -1);
		if (spin)
			adam_spinner(0, i / 40 % 2 ? 3 : -2);
		adam_run_frame();
		adam_sound(sound, 800 + i % 2);
	}
}

static uint8_t *save(uint32_t *size)
{
	struct snapshot_io io = {SNAPSHOT_SIZE, NULL, 0, 5};
	uint8_t *data;
	adam_state(&io);
	*size = io.at;
	data = malloc(io.at);
	io = (struct snapshot_io) {SNAPSHOT_SAVE, data, 0, 5};
	adam_state(&io);
	if (io.at != *size) {
		printf("saves %u bytes and not %u\n", io.at, *size);
		exit(1);
	}
	return data;
}

/* Where the two sound chips are in the waves they make depends on how much of the
   sound was asked for, which is the audio thread's business: only their registers
   have to be the same. */
static void without_waves(uint8_t *data)
{
	struct snapshot_io io = {SNAPSHOT_SIZE, NULL, 0, 5};
	uint32_t from;
	sn76489 sn;
	ay8910 ay;
	z80_state(&io, &core->cpu);
	tms_state(&io, &core->vdp);
	sn_state(&io, &core->sn_mirror);
	from = io.at;
	io.way = SNAPSHOT_LOAD;
	io.data = data;
	sn_state(&io, &sn);
	ay_state(&io, &ay);
	memset(sn.counter, 0, sizeof sn.counter);
	memset(sn.out, 0, sizeof sn.out);
	sn.lfsr = 0;
	sn.noise_counter = sn.noise_out = 0;
	memset(ay.tone_counter, 0, sizeof ay.tone_counter);
	memset(ay.tone_out, 0, sizeof ay.tone_out);
	ay.noise_counter = ay.noise_out = 0;
	ay.noise_lfsr = 0;
	ay.env_counter = ay.env_pos = ay.env_alt = ay.env_hold = ay.env_held = 0;
	io = (struct snapshot_io) {SNAPSHOT_SAVE, data, from};
	sn_state(&io, &sn);
	ay_state(&io, &ay);
}

static uint32_t picture_sum(void)
{
	static uint16_t pixels[H19_W * H19_H];
	int lines;
	const uint16_t *f;
	if (adam_showing_columns80()) {
		h19_draw(pixels, H19_W, 1, 0, 1, 0);
		return (uint32_t) crc32(0, (const Bytef *) pixels, sizeof pixels);
	}
	if (settings.f18a) {
		f = f18a_picture(&lines);
		return (uint32_t) crc32(0, (const Bytef *) f, (uInt) (lines * F18A_W * 2));
	}
	return (uint32_t) crc32(0, (const Bytef *) adam_picture(), ADAM_PICTURE_W * ADAM_PICTURE_H * 2);
}

static int compare(const char *what, const uint8_t *a, const uint8_t *b, uint32_t size)
{
	uint32_t i, first = 0, n = 0;
	for (i = 0; i < size; i++)
		if (a[i] != b[i] && n++ == 0)
			first = i;
	if (n > 0)
		printf("%s: %u bytes of %u differ, the first at %u: %02X, %02X\n", what, n, size,
		       first, a[first], b[first]);
	return n == 0;
}

int main(int argc, char **argv)
{
	struct adam_settings s = {.sgm = 1, .memory_expander = 64, .sound_rate = 48000,
	                          .clock = 1, .synthesizer = 1};
	const char *cart_file = NULL, *disk = NULL, *hard = NULL;
	int before = 600, after = 400, i, ok;
	uint8_t *first, *again, *one, *two;
	uint32_t size, size2, picture;
	struct snapshot_io io;

	if (argc < 6)
		return 2;
	load(argv[1], rom[0], 0x2000);
	load(argv[2], rom[1], 0x2000);
	load(argv[3], rom[2], 0x8000);
	s.os7 = rom[0];
	s.eos = rom[1];
	s.writer = rom[2];
	if (strcmp(argv[4], "-") != 0) {
		load(argv[4], rom[3], 0x800);
		s.speech = rom[3];
	}
	for (i = 6; i < argc; i++) {
		const char *a = argv[i];
		if (strcmp(a, "cv") == 0) s.colecovision = 1;
		else if (strcmp(a, "f18a") == 0) s.f18a = 1;
		else if (strcmp(a, "orphanware") == 0) s.columns80 = COLUMNS80_ORPHANWARE;
		else if (strcmp(a, "eve") == 0) s.columns80 = COLUMNS80_EVE;
		else if (strcmp(a, "spin") == 0) spin = 1;
		else if (strncmp(a, "k=", 2) == 0) s.memory_expander = atoi(a + 2);
		else if (strncmp(a, "cart=", 5) == 0) cart_file = a + 5;
		else if (strncmp(a, "disk=", 5) == 0) disk = a + 5;
		else if (strncmp(a, "hard=", 5) == 0) hard = a + 5;
		else if (strncmp(a, "type=", 5) == 0) text = a + 5;
		else if (strncmp(a, "frames=", 7) == 0) before = atoi(a + 7);
		else if (strncmp(a, "more=", 5) == 0) after = atoi(a + 5);
		else return 2;
	}
	if ((cart_file != NULL && adam_cartridge_insert(cart_file) != 0)
	    || (disk != NULL && adam_media_insert(0, disk) != 0)
	    || (hard != NULL && adam_hard_drive_insert(0, hard) != 0) || adam_start(&s) != 0) {
		printf("cannot start\n");
		return 2;
	}
	if (cart_file != NULL && !s.colecovision)
		adam_reset(1, 0);
	run(before, "");
	first = save(&size);
	run(after, text);
	one = save(&size2);
	picture = picture_sum();

	/* Another machine, which was somewhere else and has something else waiting. */
	adam_start(&s);
	run(137, "\x1b" "x~");
	adam_key('z');
	io = (struct snapshot_io) {SNAPSHOT_LOAD, first, 0, 5};
	adam_state(&io);
	again = save(&size2);
	ok = size2 == size && compare("loaded", first, again, size);
	run(after, text);
	two = save(&size2);
	without_waves(one);
	without_waves(two);
	ok &= compare("gone on", one, two, size);
	if (picture != picture_sum()) {
		printf("the picture differs\n");
		ok = 0;
	}
	/* Something must have happened, or this shows nothing. */
	without_waves(first);
	for (i = 0; i < (int) size && first[i] == one[i]; i++)
		;
	if (i == (int) size) {
		printf("nothing changed meanwhile\n");
		ok = 0;
	}
	printf("%s  snapshot: %s goes on the same (%u bytes)\n", ok ? "PASS" : "FAIL", argv[5], size);
	return !ok;
}
