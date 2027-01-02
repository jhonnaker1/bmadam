/*
 * supercart_test.c - Opcode's Super Game Cartridge (src/port/supercart.c): its banks, its
 * flash chip, and the file of what a game saves. Run by run_tests.sh in a folder of its own.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "../../src/port/supercart.c"

#undef fopen
FILE *__wrap_fopen(const char *path, const char *mode) { return fopen(path, mode); }

#define SIZE 0x20000u
static uint8_t image[SIZE], as_it_came[SIZE];
static int failed;

static void check(int ok, const char *what)
{
	printf("%s  supercart: %s\n", ok ? "PASS" : "FAIL", what);
	failed |= !ok;
}

/* A write to the chip's own address, through the window at E000H as the games do. */
static void chip_write(uint32_t address, uint8_t value)
{
	supercart_write(0x7ffe, (uint8_t) (address / BANK));
	supercart_write((uint16_t) (0x6000 + address % BANK), value);
}

static void unlock(void)
{
	chip_write(0x5555, 0xaa);
	chip_write(0x2aaa, 0x55);
}

static void erase(uint32_t address)
{
	unlock();
	chip_write(0x5555, 0x80);
	unlock();
	chip_write(address, 0x30);
}

static void program(uint32_t address, uint8_t value)
{
	unlock();
	chip_write(0x5555, 0xa0);
	chip_write(address, value);
}

static void insert(const char *path)
{
	memcpy(image, as_it_came, SIZE);
	supercart_insert(image, SIZE);
	supercart_load(path, (uint32_t) crc32(0, as_it_came, SIZE));
}

static int exists(const char *path)
{
	return access(path, F_OK) == 0;
}

int main(void)
{
	struct snapshot_io io = {SNAPSHOT_SIZE, NULL, 0, 5};
	static const uint16_t window[4] = {0x2000, 0x4000, 0x6000, 0x0000};
	uint8_t state[16];
	char name[64], other[64];
	unsigned i, r, ok;
	FILE *f;

	for (i = 0; i < SIZE; i++)
		image[i] = (uint8_t) (i / BANK * 16 + i % 13);
	image[0] = 0x55;
	image[1] = 0xaa;
	check(supercart_is(image, SIZE), "one with its header at the start");
	image[SIZE - 0x4000] = 0xaa;
	image[SIZE - 0x4000 + 1] = 0x55;
	check(!supercart_is(image, SIZE), "a MegaCart, with it in the last 16K, isn't one");
	image[0] = 0;
	check(!supercart_is(image, SIZE), "nor one with it only there");
	image[0] = 0x55;
	image[SIZE - 0x4000] = 0;
	check(!supercart_is(image, 0x8000), "nor a cartridge of 32K");
	memcpy(as_it_came, image, SIZE);

	insert("x.rom");
	check(supercart_read(0) == 0x55 && supercart_read(1) == 0xaa, "it starts with its first bank");
	for (ok = 1, r = 0; r < 4; r++)
		for (i = 0; i < SIZE / BANK; i++) {
			supercart_write((uint16_t) (0x7ffc + r), (uint8_t) i);
			ok &= supercart_read(window[r] + 7) == image[i * BANK + 7];
			ok &= supercart_read(window[r] + BANK - 1) == image[i * BANK + BANK - 1];
		}
	check(ok, "each window shows every bank");
	supercart_write(0x7fff, 16 + 3);
	check(supercart_read(7) == image[3 * BANK + 7], "a bank past the end goes round");
	supercart_reset();
	check(supercart_read(0) == 0x55, "a reset puts the first one back");

	/* The chip. */
	supercart_write(0x1234, 0);
	check(memcmp(image, as_it_came, SIZE) == 0, "a write that is no command does nothing");
	chip_write(0x5555, 0xaa);
	chip_write(0x2aaa, 0x54);
	chip_write(0x5555, 0xa0);
	chip_write(0x1f000, 0);
	check(memcmp(image, as_it_came, SIZE) == 0, "nor does a wrong one");
	erase(0x1f123);
	for (ok = 1, i = 0; i < SIZE; i++)
		ok &= image[i] == (i >= 0x1f000 ? 0xff : as_it_came[i]);
	check(ok, "4K is erased, and no more");
	check(supercart_save(FALSE) == 0 && !exists("none"), "nothing is kept without a folder");
	program(0x1f004, 0x3c);
	chip_write(0x1f005, 0x12);
	check(image[0x1f004] == 0x3c && image[0x1f005] == 0xff, "one byte is programmed at a time");
	program(0x1f004, 0xf0);
	check(image[0x1f004] == 0x30, "and only 1s can be made 0s");

	/* The file. */
	supercart_folder("saves");
	insert("/somewhere/My Game.rom");
	snprintf(name, sizeof name, "saves/My Game-%08x.sav", (unsigned) crc32(0, as_it_came, SIZE));
	check(!exists("saves") && supercart_save(TRUE) == 0 && !exists("saves"), "no file without a save");
	erase(0x1f000);
	program(0x1f000, 42);
	supercart_save(FALSE);
	check(!exists(name), "it waits for the game to finish");
	supercart_save(FALSE);
	check(exists(name), "then there is a file");
	insert("/elsewhere/Renamed.rom");
	check(image[0x1f000] == 42 && image[0x1f001] == 0xff && image[0x1e000] == as_it_came[0x1e000],
	      "it is back, though the cartridge has another name");
	program(0x1f001, 43);
	supercart_save(TRUE);
	insert("My Game.rom");
	check(image[0x1f000] == 42 && image[0x1f001] == 43, "a second save replaces the first");
	snprintf(other, sizeof other, "%s.new", name);
	check(!exists(other) && rename(name, other) == 0, "no other file is left");
	insert("My Game.rom");
	check(image[0x1f001] == 43, "a save whose replacing was cut short is found");
	rename(other, name);
	f = fopen(name, "r+b");
	fseek(f, 100, SEEK_SET);
	fputc(1, f);
	fclose(f);
	insert("My Game.rom");
	check(memcmp(image, as_it_came, SIZE) == 0, "a damaged one is left alone");
	as_it_came[500]++;
	insert("My Game.rom");
	erase(0x1f000);
	supercart_save(TRUE);
	check(exists(name), "another version of the game has a file of its own");

	/* A snapshot in the middle of a command. */
	supercart_state(&io);
	unlock();
	chip_write(0x5555, 0xa0);
	supercart_write(0x7ffe, 15);
	io = (struct snapshot_io) {SNAPSHOT_SAVE, state, 0, 5};
	supercart_state(&io);
	supercart_reset();
	io = (struct snapshot_io) {SNAPSHOT_LOAD, state, 0, 5};
	supercart_state(&io);
	supercart_write(0x6000 + 0x1005, 7);
	check(image[0x1f005] == 7, "a snapshot has the banks and the command");
	supercart_insert(NULL, 0);
	supercart_reset();
	check(supercart_save(TRUE) == 0, "and without a cartridge nothing happens");
	return failed;
}
