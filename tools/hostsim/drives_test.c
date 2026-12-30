/*
 * drives_test.c - the blocks of disk images and data packs (src/port/
 * machine.c): where each half goes in the file, read back, and the end of the
 * image. No ROMs needed. Run by run_tests.sh.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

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

static int failed;

static void check(int ok, const char *what)
{
	printf("%s  drives: %s\n", ok ? "PASS" : "FAIL", what);
	failed += !ok;
}

/* Writes every block of a new image of BLOCKS in DRIVE (AdamNet's NODE),
   reads them back, and looks at the file. */
static void image(const char *path, int drive, int node, int blocks, int interleaved)
{
	static uint8_t file[256 * 1024];
	uint8_t block[1024], back[1024];
	int b, i, written = 1, same = 1, placed = 1;
	FILE *f = fopen(path, "wb");
	fwrite(file, 1, (size_t) blocks * 1024, f);
	fclose(f);
	check(adam_media_insert(drive, path) == 0, path);
	/* Backwards, so that no write follows on from the one before. */
	for (b = blocks - 1; b >= 0; b--) {
		for (i = 0; i < 1024; i++)
			block[i] = (uint8_t) (b * 7 + i / 512 * 101 + i);
		written &= drive_write(NULL, node, (uint32_t) b, block) == ADAMCORE_BLOCK_OK;
		written &= drive_read(NULL, node, (uint32_t) b, back) == ADAMCORE_BLOCK_OK;
		same &= memcmp(block, back, 1024) == 0;
	}
	check(written, "every block is written and read");
	check(drive_read(NULL, node, (uint32_t) blocks, back) == ADAMCORE_BLOCK_NO_BLOCK
	      && drive_write(NULL, node, (uint32_t) blocks, block) == ADAMCORE_BLOCK_NO_BLOCK,
	      "none past the end");
	for (b = 0; b < blocks; b++) {
		for (i = 0; i < 1024; i++)
			block[i] = (uint8_t) (b * 7 + i / 512 * 101 + i);
		same &= drive_read(NULL, node, (uint32_t) b, back) == ADAMCORE_BLOCK_OK
		        && memcmp(block, back, 1024) == 0;
	}
	check(same, "and is what was written");
	adam_media_insert(drive, NULL);
	f = fopen(path, "rb");
	placed = fread(file, 1, sizeof file, f) == (size_t) blocks * 1024 && fgetc(f) == EOF;
	fclose(f);
	for (b = 0; b < blocks; b++)
		for (i = 0; i < 1024; i++) {
			long at = b * 1024L + i;
			if (interleaved && i >= 512)
				at = b * 1024L + (b % 4 < 2 ? 2560 : -1536) + i - 512;
			placed &= file[at] == (uint8_t) (b * 7 + i / 512 * 101 + i);
		}
	check(placed, interleaved ? "its halves 5:1 interleaved in the file" : "in order in the file");
	memset(file, 0, sizeof file);
}

/* The two data pack drives are apart, and an empty one says so. */
static void second_tape(void)
{
	uint8_t one[1024], two[1024], back[1024];
	memset(one, 1, sizeof one);
	memset(two, 2, sizeof two);
	adam_media_insert(ADAM_TAPE_DRIVE, "test.ddp");
	check(drive_status(NULL, 8) == ADAMCORE_BLOCK_OK
	      && drive_status(NULL, ADAMCORE_BLOCK_TAPE2) == ADAMCORE_BLOCK_NO_MEDIA
	      && drive_read(NULL, ADAMCORE_BLOCK_TAPE2, 1, back) == ADAMCORE_BLOCK_NO_MEDIA
	      && drive_write(NULL, ADAMCORE_BLOCK_TAPE2, 1, two) == ADAMCORE_BLOCK_NO_MEDIA,
	      "the second data pack drive is empty");
	adam_media_insert(ADAM_TAPE_DRIVE_2, "test2.ddp");
	drive_write(NULL, 8, 5, one);
	drive_write(NULL, ADAMCORE_BLOCK_TAPE2, 5, two);
	check(drive_read(NULL, 8, 5, back) == ADAMCORE_BLOCK_OK && memcmp(back, one, 1024) == 0
	      && drive_read(NULL, ADAMCORE_BLOCK_TAPE2, 5, back) == ADAMCORE_BLOCK_OK
	      && memcmp(back, two, 1024) == 0, "each data pack drive has its own");
	adam_media_insert(ADAM_TAPE_DRIVE, NULL);
	check(drive_status(NULL, 8) == ADAMCORE_BLOCK_NO_MEDIA
	      && drive_status(NULL, ADAMCORE_BLOCK_TAPE2) == ADAMCORE_BLOCK_OK,
	      "ejecting the first leaves the second");
	settings.fujinet_port = 9997;
	check(drive_status(NULL, 8) == ADAMCORE_BLOCK_NO_DRIVE, "an empty one is left to FujiNet");
	settings.fujinet_port = 0;
	adam_media_insert(ADAM_TAPE_DRIVE_2, NULL);
}

int main(void)
{
	image("test.dsk", 0, 4, 160, TRUE);
	image("test.ddp", ADAM_TAPE_DRIVE, 8, 256, FALSE);
	image("test2.ddp", ADAM_TAPE_DRIVE_2, ADAMCORE_BLOCK_TAPE2, 256, FALSE);
	second_tape();
	return failed != 0;
}
