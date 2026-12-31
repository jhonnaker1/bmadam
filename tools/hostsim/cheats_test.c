/*
 * cheats_test.c - cheat files and the search (src/port/cheats.c), on a stand-in for the
 * machine's memory. No ROMs needed. Run by run_tests.sh.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include "../../src/port/cheats.c"

static uint8_t memory[0x10000];
static int cartridge = 1, notices;
static unsigned starts = 1;
static uint32_t sum = 0x1234abcd;
static const char *cart_file = "/cartridges/The Game, 2 (1983) (Coleco).rom";
static const char *disk_file = "/disks/My Game.dsk";

#undef fopen
FILE *__wrap_fopen(const char *path, const char *mode) { return fopen(path, mode); }
int adam_is_colecovision(void) { return cartridge; }
int adam_game_mode(void) { return 0; }
unsigned adam_starts(void) { return starts; }
const char *adam_cartridge_path(void) { return cart_file; }
const char *adam_media_path(int drive) { return drive == 0 ? disk_file : ""; }
const char *adam_expansion_rom_path(void) { return ""; }
uint32_t adam_cartridge_sum(void) { return sum; }
int adam_memory(unsigned a)
{
	return a <= 0xffff && (!cartridge || (a >= 0x7000 && a < 0x7400)) ? memory[a] : -1;
}
void adam_set_memory(unsigned a, uint8_t v) { if (adam_memory(a) >= 0) memory[a] = v; }
void osd_notify(const char *text) { (void) text; notices++; }
void bmadam_card_path(char *path, unsigned size, const char *dir, const char *name)
{
	snprintf(path, size, "%s/%s", dir, name);
}

static int failed_tests;

static void check(int ok, const char *what)
{
	printf("%s  cheats: %s\n", ok ? "PASS" : "FAIL", what);
	failed_tests += !ok;
}

static void put(const char *name, const char *text)
{
	char path[300];
	FILE *f;
	snprintf(path, sizeof path, "cheats/%s", name);
	f = fopen(path, "wb");
	fputs(text, f);
	fclose(f);
}

static int named(const char *name)
{
	int i;
	for (i = 0; bmadam_cheat(i) != NULL; i++)
		if (strcmp(bmadam_cheat(i)->name, name) == 0)
			return i;
	return -1;
}

int main(void)
{
	char why[160];
	uint16_t address;
	int value, i;
	unsigned seed = 1;

	mkdir("cheats", 0777);
	check(bmadam_cheats_load() == 0, "none without files");

	put("The Game 2 (USA).cht",
	    "\xef\xbb\xbf" "cheats = \"9\"\r\n\r\ncheat0_desc = \"Lives\"\r\ncheat0_address = \"52\"\r\n"
	    "cheat0_value = \"153\"\r\ncheat0_memory_search_size = \"2\"\r\n"
	    "cheat0_address_bit_position = \"15\"\r\n"
	    "cheat1_desc = \"Time\"\ncheat1_address = \"604\"\ncheat1_value = \"14649\"\n"
	    "cheat2_desc = \"Out of it\"\ncheat2_address = \"83265\"\ncheat2_value = \"1\"\n"
	    "cheat3_desc = \"Empty\"\ncheat3_address = \"\"\ncheat3_value = \"\"\ncheat3_code = \"\"\n"
	    "cheat4_desc = \"Down\"\ncheat4_address = \"1\"\ncheat4_value = \"1\"\ncheat4_cheat_type = \"3\"\n"
	    "cheat5_desc = \"Row\"\ncheat5_address = \"16\"\ncheat5_value = \"1\"\n"
	    "cheat5_repeat_count = \"3\"\ncheat5_repeat_add_to_address = \"2\"\ncheat5_repeat_add_to_value = \"5\"\n"
	    "cheat6_desc = \"Bits\"\ncheat6_address = \"32\"\ncheat6_value = \"255\"\n"
	    "cheat6_memory_search_size = \"0\"\ncheat6_address_bit_position = \"4\"\n"
	    "cheat7_desc = \"Big\"\ncheat7_address = \"40\"\ncheat7_value = \"258\"\ncheat7_big_endian = \"true\"\n"
	    "cheat8_desc = \"Four\"\ncheat8_address = \"44\"\ncheat8_value = \"151587081\"");
	put("The Game (USA).cht", "cheat0_desc = \"Wrong\"\ncheat0_address = \"1\"\ncheat0_value = \"1\"\n");
	put("notes.txt", "cheat0_desc = \"Wrong\"\n");
	check(bmadam_cheats_load() == 6 && named("Wrong") < 0,
	      "a file is found by the game's name, and only what can be used is");
	bmadam_cheats_frame();
	check(memory[0x7034] == 0, "all are off at first");
	for (i = 0; bmadam_cheat(i) != NULL; i++)
		bmadam_cheat_set(i, TRUE);
	memory[0x7020] = 1;
	bmadam_cheats_frame();
	check(memory[0x7034] == 153, "a number, from 7000H on");
	check(memory[0x725c] == 0x39 && memory[0x725d] == 0x39, "one of two bytes");
	check(memory[0x702c] == 9 && memory[0x702f] == 9, "and of four");
	check(memory[0x7010] == 1 && memory[0x7012] == 6 && memory[0x7014] == 11 && memory[0x7011] == 0,
	      "a row of them");
	check(memory[0x7020] == 5, "a bit");
	check(memory[0x7028] == 1 && memory[0x7029] == 2, "the most significant byte first");
	memory[0x7034] = 3;
	bmadam_cheats_load();
	bmadam_cheats_frame();
	check(memory[0x7034] == 153, "those that are on stay on when the files are read again");
	starts++;
	memory[0x7034] = 3;
	bmadam_cheats_frame();
	check(memory[0x7034] == 153, "and when the cartridge starts again");

	/* The search. */
	memset(memory, 0, sizeof memory);
	for (i = 0; bmadam_cheat(i) != NULL; i++)
		bmadam_cheat_set(i, FALSE);
	for (i = 0x7000; i < 0x7400; i++)
		memory[i] = (uint8_t) (seed = seed * 1103515245u + 12345u, seed >> 16);
	memory[0x7100] = 0x10;           /* ten, in decimal digits */
	bmadam_search_start();
	check(bmadam_search_left() == 0x400, "a search starts with all the cartridge's memory");
	memory[0x7100] = 0x09;
	memory[0x7200]++;
	bmadam_search(SEARCH_DOWN_1, 0);
	check(bmadam_search_left() == 1 && bmadam_search_place(0, &address, &value)
	      && address == 0x7100 && value == 9, "10 to 9 in decimal digits is one less");
	bmadam_search(SEARCH_SAME, 0);
	check(bmadam_search_left() == 1, "the same");
	memory[0x7100] = 0x12;
	bmadam_search(SEARCH_IS, 12);
	check(bmadam_search_left() == 1, "12 in decimal digits is 12");
	bmadam_search(SEARCH_CHANGED, 0);
	check(bmadam_search_left() == 0 && !bmadam_search_place(0, &address, &value), "none left");

	/* BMAdam's own file. */
	check(bmadam_cheat_add("My \"own\"", 0x7100, 77, why, sizeof why), "a new one is saved");
	bmadam_cheats_frame();
	check(memory[0x7100] == 77 && bmadam_cheats_load() == 7 && named("My 'own'") >= 0
	      && bmadam_cheat(named("My 'own'"))->on, "and is on, beside the others");
	sum++;
	check(bmadam_cheats_load() == 6, "it isn't there for another version of the cartridge");
	check(bmadam_cheat_add("Other", 0x7101, 1, why, sizeof why) && bmadam_cheats_load() == 7
	      && named("Other") >= 0, "which can have its own");
	sum--;
	check(bmadam_cheats_load() == 7 && named("My 'own'") >= 0, "and the first is still there");
	check(!bmadam_cheat_is_own(named("Lives")) && !bmadam_cheat_delete(named("Lives")),
	      "a file from elsewhere is left alone");
	check(bmadam_cheat_delete(named("My 'own'")) && bmadam_cheats_load() == 6, "deleted");

	/* The ADAM's programs. */
	bmadam_cheat_set(named("Lives"), TRUE);
	cartridge = 0;
	starts++;
	notices = 0;
	memset(memory, 0, sizeof memory);
	bmadam_cheats_frame();
	check(notices == 1 && memory[0x7034] == 0, "another program switches them off");
	check(strcmp(bmadam_cheats_program(), "My Game") == 0, "a disk's name");
	check(bmadam_cheats_load() == 0, "and there are none for it");
	check(!bmadam_cheats_use_file("cheats/The Game 2 (USA).cht", why, sizeof why)
	      && strstr(why, "cartridge") != NULL, "a cartridge's file is refused");
	bmadam_search_start();
	check(bmadam_search_left() == 0x10000, "a search has all of the ADAM's 64K");
	check(bmadam_cheat_add("Low", 0x0123, 5, why, sizeof why)
	      && bmadam_cheat_add("High", 0xd000, 6, why, sizeof why), "cheats anywhere in it");
	disk_file = "/disks/Side 2.dsk";
	bmadam_cheats_frame();
	check(memory[0x0123] == 5 && memory[0xd000] == 6 && memory[0x7123] == 0,
	      "stay on when the disk is changed");
	starts++;
	memory[0x0123] = 0;
	bmadam_cheats_frame();
	check(memory[0x0123] == 0, "off when the ADAM starts again");
	disk_file = "/disks/My Game.dsk";
	starts++;
	bmadam_cheats_frame();
	check(bmadam_cheats_load() == 2 && bmadam_cheat(0)->address == 0x0123 && !bmadam_cheat(0)->on,
	      "and there again, off, with the disk");
	disk_file = "";
	starts++;
	check(strcmp(bmadam_cheats_program(), "ADAM") == 0, "with nothing in the drives");

	/* Files that aren't right. */
	cartridge = 1;
	starts++;
	put("bad.cht", "= \"\"\ncheat-1_value = \"1\"\ncheat999999_value = \"3\"\ncheat0_\ncheat0_value\n"
	    "\"\"\"=\"\"\"\ncheat1_repeat_count = \"99999999999\"\ncheat1_address = \"1023\"\n"
	    "cheat1_value = \"1\"\ncheat1_repeat_add_to_address = \"4294967295\"\n");
	check(bmadam_cheats_use_file("cheats/bad.cht", why, sizeof why), "nonsense in a file is passed over");
	for (i = 0; bmadam_cheat(i) != NULL; i++)
		bmadam_cheat_set(i, TRUE);
	bmadam_cheats_frame();
	check(!bmadam_cheats_use_file("cheats/none.cht", why, sizeof why), "a file that isn't there");
	return failed_tests != 0;
}
