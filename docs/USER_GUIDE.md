# BMAdam User Guide

BMAdam turns a Raspberry Pi into a Coleco ADAM, or a ColecoVision. It
runs the adamcore emulator on the bare hardware, so it starts in a couple
of seconds and can be switched off at any time.

**Contents:** [The SD card](#the-sd-card) ·
[The ROMs](#the-roms) ·
[ADAM or ColecoVision](#adam-or-colecovision) (memory, clock, speech, F18A, 80 columns) ·
[Disks and data packs](#disks-and-data-packs) ·
[Hard drives](#hard-drives) ·
[Cartridges](#cartridges) ·
[USB sticks](#usb-sticks) ·
[Profiles](#profiles) ·
[Snapshots](#snapshots) ·
[Cheats](#cheats) ·
[The menu](#the-menu) ·
[Keyboard](#keyboard) ·
[Hand controllers](#hand-controllers) (Super Action, mouse and gamepad as a wheel) ·
[Display](#display) ·
[Printer](#printer) ·
[FujiNet](#fujinet) ·
[The modem](#the-modem) ·
[Networking and the web UI](#networking-and-the-web-ui) ·
[Options](#options) ·
[Logging](#logging) ·
[Troubleshooting](#troubleshooting)

## The SD card

| File or folder   | What it is                                                  |
|------------------|-------------------------------------------------------------|
| `kernel8-rpi4.img`, `kernel_2712.img`, `kernel8-32.img`, `kernel7.img`, `kernel.img` | BMAdam for the Pi 4 and Pi 400, the Pi 5, 500 and 500+, the Pi 3 and Zero 2 W, the Pi 2, and the Pi Zero and Zero W |
| `bootcode.bin`, `start.elf`, `fixup.dat`, `start4.elf`, `fixup4.dat`, `armstub8-rpi4.bin`, `*.dtb`, `overlays/` | Raspberry Pi firmware |
| `config.txt`     | Raspberry Pi firmware settings: the display mode            |
| `cmdline.txt`    | BMAdam's options (see Options)                              |
| `bmadam.cfg`     | Settings changed in BMAdam's menu, and the media in the drives (written by BMAdam) |
| `roms/`          | The ADAM's ROMs: yours (see The ROMs)                       |
| `disks/`         | Disk images (`.dsk`)                                        |
| `datapacks/`     | Data packs (`.ddp`)                                         |
| `harddisks/`     | Hard drives (`.hdd`; made with the first one)               |
| `cartridges/`    | ColecoVision cartridges (`.col`, `.rom`, `.bin`)            |
| `screencaptures/` | Screen captures (made with the first one)                  |
| `snapshots/`     | Snapshots (`.snap`; made with the first one)                |
| `saves/`         | Scores and options that games keep in their cartridge (`.sav`; made with the first one; see [Cartridges](#cartridges)) |
| `cheats/`        | Cheat files (`.cht`; yours, or made with the first cheat you find) |
| `printouts/`     | What the ADAM printed (made with the first one)             |
| `profiles/`      | Profiles (made with the first one)                          |
| `phonebook.txt`  | The modem's phone book (made with the first number; see [The modem](#the-modem)) |
| `wpa_supplicant.conf` | Your Wi-Fi network (written by the menu's *Network*, or by you) |
| `bmadam.log`     | The log, if it is switched on (see [Logging](#logging))      |
| `bmadam-manifest.txt` | What each release's files are, for the updater (see [UPDATER.md](UPDATER.md)) |
| `backup/`        | What the updater replaced                                   |
| `firmware/`      | Wi-Fi firmware                                              |
| `licenses/`      | The licences of the software in BMAdam                      |

What the ADAM writes to a disk or data pack goes straight to its file,
and BMAdam pushes everything out to the card every second, so the Pi can
be switched off at any time (give it a few seconds after saving).

## The ROMs

Coleco's ROMs are copyrighted, so they aren't on the card. Copy yours to
the `roms` folder; [ROMS.txt](ROMS.txt) (also `roms/README.txt` on the
card) says which files: the ColecoVision's BIOS (`OS7.ROM`), the ADAM's EOS
(`EOS.ROM`) and SmartWriter (`WRITER.ROM`), or MAME's `adam` set
unzipped. A ColecoVision needs only the BIOS.

Without them BMAdam says which are missing; the menu (F12) and the web UI
still work, to copy them to the card.

## ADAM or ColecoVision

*Machine* in the menu chooses:

- **Coleco ADAM**: the computer. At power on, and at its **computer
  reset**, it starts from the first drive with something to start in it
  (disk drives 1 to 4, then data drive 1), or SmartWriter, its
  electronic typewriter, if none has. Its **game reset** starts the
  cartridge, as a ColecoVision would. Super Games on data packs and disks,
  SmartBASIC and CP/M run on it.
- **ColecoVision**: the game console (the ADAM's ColecoVision side on its
  own, with no drives or keyboard). The cartridge starts at power on.

*Super Game Module* (on by default) adds the Opcode Super Game Module,
which many homebrew games need: on a ColecoVision its memory and sound
chip, on an ADAM its sound chip (the ADAM has the memory already).

*Memory Expander* is the memory card in the ADAM's third slot: Coleco's 64K,
or one of the later 256K, 512K, 1MB and 2MB cards. It takes programs that
know the bigger cards: TDOS and versions of CP/M changed for them (their RAM
disk grows to 990K) and PowerPAINT (up to 512K). Coleco's own CP/M 2.2
uses 64K of any. 1MB is the most to choose for a RAM disk: with 2MB a CP/M
tried here got its free space wrong. Choosing another size switches the ADAM
off and on, so a RAM disk is lost; a computer reset keeps it.

*Expansion ROM* is the ROM in the ADAM's second slot: up to 32K, which the ADAM
starts by itself when it is switched on, or at a computer reset. *Put In an
Expansion ROM* offers the files in the card's `roms` folder (`.rom`, `.bin`),
and switches the ADAM off and on; *Take It Out* does the same without it. None
comes with BMAdam. Those tried:

- **Hard drive boot ROMs** for the IDE card (MicroFox's 5.0): the ADAM starts from
  [hard drive](#hard-drives) 1, with no disk in. A disk in drive 1 that starts
  still comes first
- **SmartBASIC** 1.0 and 1.1 in ROM: a menu starts it, or goes on to the drives
- **SmartBASIC with a RAM disk**, which is drive 7. Choose a *Memory Expander* of
  64K or 256K: with 512K and more these stop, and SmartWriter starts
- **ADAM's Desk Top**, and Eric Pearson's diagnostics

It isn't for cartridges, which have a slot of their own, and a ColecoVision has no
place for one.

*Clock Card (Eve SS-CC)* is the clock of Eve Electronics' speech and clock
card, on by default, for the ADAM programs that look for one. TDOS does: install
it (`40TDOS45`) with the card in, and its `DATE` program shows the date and time.
So do Eve's and Orphanware's own clock programs. (Those two count the days of the
week differently: with Orphanware's, set the day with its *WEEK DAY* first.)
The clock has the network's time (set `timezone`, see Networking and the web UI). Without a
network it starts at 1 January 2026, and a time a program sets lasts until the Pi
is switched off.

The card speaks as well, if its speech chip's ROM is in the `roms` folder (see
[ROMS.txt](ROMS.txt)): with Eve's own programs, ADAMtalk and others. Without
the ROM they run, but say nothing. The chip goes on with its last sound until a
program gives it a pause, and some don't: Eve's clock program leaves an *s*
sounding after the time. Its next words, or a reset, end it.

*Speech Synthesizer (Lundy)* is the ADAM Speech Synthesizer, Eric Pearson's
design sold by Lundy Electronics, on by default. It has the same speech chip as
Eve's card, and needs the same ROM, but programs find it in another place: it is
for the versions "for ADAM Speech Synthesizer" of ADAMtalk, *Beyond Trek*,
*Chess Champ*, *PowerPAINT* and others, and for ColecoVision games that
know it. Both can be in at once. Without the ROM they run, but say nothing.

How loud both cards speak beside the music and other sounds is *Sound*, *Speech
Volume*: 100% to begin with, up to 200% if speech is hard to make out, or less,
down to *Off*. It changes at once, and is the same in all profiles.

ADAMtalk, for either card, shows a black screen if its disk is in when the ADAM
is switched on. Start it from SmartWriter: put the disk in then, and choose
*Computer Reset*.

*Video Chip* puts an F18A in the place of the ADAM's or the ColecoVision's
TMS9928A, as its owners did. It has 80 columns, up to 30 lines, 64 colours of
4096, scrolling, more sprites on a line and a processor of its own, for programs
that know it: CP/M 3.0a for the F18A, *CGAnabalt* and *Domino Man*, which won't
start without one. Everything else looks as it did, in the F18A's slightly
different colours. Choosing the other chip switches the machine off and on. *Black and
White* and *Green Monitor* (Video, Colours) work with it; *Strong Colours* does
nothing. The logo a real one shows for its first seconds isn't there.

*80-Column Unit* connects one of the 80-column displays made for the ADAM, for
software written for them: Orphanware's or Eve Electronics' VD-MB. They
are terminals (they do what a Heath H19 does) with a screen of their own, 80
columns by 24 lines and a 25th, beside the ADAM's. BMAdam shows one of the two:
the ADAM's after a reset, the unit's as soon as a program sends it something.
**Shift+F11** switches between them. It has no effect on SmartWriter, SmartBASIC
or games, which only know the ADAM's screen.

TDOS, the CP/M for the ADAM, works in 80 columns: from a TDOS disk run `80OBS45`
(Orphanware) or `80EVE45` (Eve) and answer its questions, each with Return. The
disk it writes starts in 80 columns with that unit connected. It needs *yes* to
the SmartKeys on line 25 to show them. Programs that ask for a terminal want
Heath H19, H89 or Zenith Z19. It does ANSI codes (`ESC [`) as well, in one colour,
which bulletin boards use: see [The modem](#the-modem). The unit's own keyboard
isn't there: the ADAM's is used.

The computer reset and the game reset are in the main menu too.

## Disks and data packs

*Disks and Data Packs* in the menu has the six drives (and the
[hard drives](#hard-drives)):

- **Disk drives 1 to 4**: disk images (`.dsk`), 160K for the ADAM's own
  drive, bigger for the later ones. Their sectors are 5:1 interleaved, as
  ADAM emulators and FujiNet keep them.
- **Data drives 1 and 2**: data packs (`.ddp`), the ADAM's digital
  tapes: 256K, read and written a block (1K) at a time, as fast as the ADAM
  asks (there is no tape to wind). The ADAM only starts from drive 1's.

*Insert* puts one in; *Insert and Start the ADAM from It* also does the
computer reset, so the ADAM starts from it. What is in the drives is kept
in `bmadam.cfg` and in again at the next start.

*New Blank Disk* and *New Blank Data Pack*, in a drive's menu, make an empty
one to save to: choose its size and type its name. It goes in the card's `disks`
or `datapacks` folder and into the drive, ready to use, with nothing to format:

- **Disk** (160K, 320K or 720K) and **Data Pack** (256K) are for SmartWriter,
  SmartBASIC, SmartLOGO and the ADAM's other programs. 160K is Coleco's own
  size, which everything knows. The name is the volume's too, up to 11
  characters of it
- **CP/M Disk** and **CP/M Data Pack** are for CP/M: they're empty, and don't
  start CP/M by themselves

The web UI's Files page makes them as well (*New disk*), in the folder it shows.

Loose files (SmartBASIC programs, CP/M programs) must be on a disk image
to be used: copy them to one with an ADAM tool on a PC.

## Hard drives

The ADAM can have one or two hard drives on Micro Innovations' IDE card. Their
images are `.hdd` (or `.img`) files, plain copies of the drive. *Disks and Data
Packs* in the menu has *Hard Drive 1* and *2*, and each has:

- **Connect a Hard Drive**: use an image from the card or a USB stick
- **Take It Away**: the ADAM without it. The image stays on the card
- **New Blank Hard Drive**: 20 or 40 MB, in the card's `harddisks` folder.
  Making it takes a little while

Each of them switches the ADAM off and on. A ColecoVision has no hard drives.

The ADAM's own ROMs know nothing of hard drives: it starts from a disk, and
that disk brings in the hard drive, unless a hard drive's boot ROM is in the
ADAM (Machine, *Expansion ROM*; see [ADAM or ColecoVision](#adam-or-colecovision)). BMAdam was made to work with AJM Software's
hard disk system for this card, which isn't included. Version 5.0 divides 20 and
40 MB drives. Version 3.9 only manages 20 MB: its table for 40 MB is wrong. (5.0
also offers 64 MB, which it can't divide.) Versions for other cards, such as 2.3,
don't work.

To set one up with version 5.0:

1. Work on a copy of AJM's disk: it can write to the disk it starts from. Put
   the copy in disk drive 1.
2. *Hard Drive 1*, *New Blank Hard Drive*, 40 MB. The ADAM starts again, and
   AJM's menu comes up.
3. F5 (*Maintenance Functions*), then Shift+F5 (*Partition Hard Disk*). Choose the
   size you made, the megabytes for EOS (the ADAM's own programs), the number of
   volumes, and the size of TDOS's drive A. **This erases the drive.**
4. F2 (*Init Directory*): Enter and Y for volume 0. F1 goes to the next volume;
   do the same for each. Then Esc.
5. F4 (*Install System*). When it asks for a blank formatted disk it is done:
   start the ADAM again (Machine, *Computer Reset*).

Do steps 2 to 5 in one go. Between dividing the drive and installing the system
the drive can't start AJM's menu, and the ADAM goes to SmartWriter; make a new
drive if that happens.

From then on, starting with AJM's disk in drive 1 brings up the menu from the hard
drive. F3 there lists the programs on the volume and starts one, F4 starts a disk.

To copy files to the hard drive, start AJM's File Manager 3.02 from its own disk
(an earlier one doesn't know this card). *Source* there goes through the hard
drive's volumes and the disk drive.

**TDOS**, which runs CP/M's programs, can use what isn't given to EOS: four drives
of up to 8 MB. It needs version 4.59M, on a 1.44 MB disk, and a hard drive set up
as above:

1. Start the ADAM from a copy of the TDOS disk and type `40itd45n`.
2. Answer 3 (disk drive 1), A (RAM disk after the drives), and the size of the
   biggest disk for each disk drive: 7, 1418K, in drive 1 for the TDOS disk
   itself. For the rest, 0 or N keeps things as they are. TDOS then prints to
   BMAdam's [parallel printer card](#the-parallel-printer-card).
3. It writes TDOS to the hard drive and to the disk. That disk now starts it, and
   so does AJM's menu (F4, then F6). A to D are the hard drive's, E to H disk
   drives 1 to 4, I and J the data drives, K the RAM disk.
   `copy e:*.com a:` copies the disk's programs over.

The files on a hard drive's image are where MAME's ADAM has them, so the two can
use the same image (`-slot2 ide`, and `-slot3 ram` for TDOS). An image is bigger
than its name says, 25 or 50 MB, because of how AJM's system counts the drive's
heads.

## Cartridges

*Cartridge* in the menu puts a ColecoVision cartridge in the slot and
starts it (on an ADAM, with the game reset): ROM files (`.col`, `.rom`,
`.bin`), of up to 32K, or up to 1 MB with MegaCart bank switching, as the
big homebrew games are, or on the board of Opcode's Super Game Cartridges
(see below). *Take the Cartridge Out* empties the slot and
switches the machine off and on.

Opcode's later games for the Super Game Module, its **Super Game Cartridges**, keep
their scores and options in the cartridge itself. BMAdam knows such a cartridge by its
file, with nothing to set, and saves what the game writes in a file of its own in the
card's `saves` folder, a second or two after the game does. The cartridge's own file is
never changed. The save stays the cartridge's if you rename that, and is the same in all
profiles; delete it to start afresh. A snapshot doesn't take scores back. This is made
from a description of the board and was tried with a test cartridge, not yet with one of
Opcode's games.

## USB sticks

Disks, data packs and cartridges can also be on USB sticks (exFAT, FAT32
or FAT16, up to three; the SD card itself has to be FAT32). While one is plugged in, the card's top folder in the
menu's file browser has a folder for it: **USB:** for the first stick
plugged in, then **USB2:** and **USB3:**. Go into it to choose a file on
the stick; **..** at its top goes back to the card. A stick plugged in
while the browser shows the card's top folder appears once the folder is
opened again.

A cartridge is read into memory when it goes in, so it stays in the slot
when the stick is pulled out. Pulling a stick out takes the disks and data
packs on it out of their drives.

## Profiles

A profile is a machine of its own: ADAM or ColecoVision, the Super Game
Module, the memory expander, the clock card and speech synthesizer, the video chip
and the 80-column unit, the cartridge, the disks, data packs and hard drives, the
hand controllers and the colours. One can be an ADAM with your SmartBASIC disks and another a
ColecoVision with a game in it. Video, sound, the printers,
network (with FujiNet and the modem) and the rest are the same in all.

Without any there is just Main, the machine the settings in `bmadam.cfg`
are for. *Profiles* in the menu has:

- **Switch to**: the machine starts again as another profile, and is that
  one at the next power-on too. The Pi doesn't reboot. What is in the
  machine's memory is lost; what it wrote to its disks is kept
- **New from the Settings Now**: a new profile with the settings, cartridge
  and media as they are, which the machine goes on running as. What you
  change from then on is the new profile's
- **Rename This Profile** and **Delete a Profile**: Main and the running one
  can't be deleted. Cartridges, disk images and data packs are never copied
  or deleted: a profile only knows where they are

The web UI's Profiles page does the same, and shows each one's machine,
cartridge and media. On the card a profile is a folder in `profiles`, with
its settings in a `bmadam.cfg` of its own, and `profiles/active.txt` says
which one starts. If that one can't be read, Main starts and says so.

## Snapshots

A snapshot is the whole machine as it is at that moment: in the middle of a game,
or with a program loaded and a text half written. **Ctrl+F12** saves one, and a
message shows its name. *Snapshots* in the menu has:

- **Save One Now**: the same as Ctrl+F12
- **Restore the Latest**: goes on from the newest one
- **Restore...**: from any of them
- **Delete...**

They are files in the card's `snapshots` folder, numbered and named like screen
captures, as in `000001-buck-rogers.snap`, and a new one never replaces another.
There is no key to restore one, so that a game can't be lost to a slip.

Restoring brings back the settings of the machine (ADAM or ColecoVision, the
memory, the cards and so on), its cartridge, its disks and data packs and its hard
drives. They become the running profile's settings, as if chosen in the menu.
What is in the machine's memory at that time is lost.

The ROMs, the cartridge, the disks and the data packs aren't in the snapshot, only
where they are:

- With another cartridge file, expansion ROM or other ROMs there it can't be restored, nor when
  a disk or data pack is missing. BMAdam says which, and nothing changes
- **What was saved on a disk isn't undone.** If a disk or data pack has changed
  since the snapshot, BMAdam asks before it goes on: the program still knows the
  disk as it was, and what it saves next can overwrite what was added since.
  Start the ADAM from the disk instead, or keep a copy of the disk image with
  the snapshot
- A hard drive is too big to check, so with one it always asks

What FujiNet is doing isn't in it either: a program that is using it when the
snapshot is made may have to ask again. A call with the modem has ended: the
program finds that there is no carrier. A later version of BMAdam may refuse
snapshots made with this one, so save your work on a disk as well.

## Cheats

A cheat keeps a number in a game's memory as it is: the lives left, the time or the
fuel. *Cheats* in the menu lists the ones there are for the game that runs. **Enter**
switches one on or off.

They are all off when BMAdam starts, and off again when another program does. A
cartridge's stay on through a reset; a disk's or a data pack's don't, as they could
spoil the program while it loads.

### Cheat files

BMAdam reads RetroArch's cheat files (`.cht`). Its collection has some for about 90
ColecoVision cartridges:
[libretro-database, cht, Coleco - ColecoVision](https://github.com/libretro/libretro-database/tree/master/cht/Coleco%20-%20ColecoVision).
None comes with BMAdam. Copy those you want to the card's `cheats` folder.

A file is found by the game's name, up to the first bracket: `Slither (USA, Europe).cht`
is for `Slither (1983) (Coleco).rom`. For a cartridge with another name, choose the
file with *Use a Cheat File...*; it is used until another program runs.

- **They may be for another version of the game**, which the files don't tell. Such a
  cheat does nothing, or makes the game go wrong: switch it off, and find your own
- They are for cartridges. The same game on an ADAM disk or data pack keeps its numbers
  elsewhere
- Some names say when to switch one off, as at the end of a level. A name too long for
  the menu is shown whole when you switch it on

### Finding one

This works for cartridges and for games on disks and data packs. For endless lives:

1. In the game, with all your lives, choose *Cheats*, *Find a Cheat*, **Start a Search**.
   The game goes on
2. Lose a life. Open the menu, *Cheats*, *Find a Cheat*, and choose **It Went Down by 1**
3. *Places left* says how many places in memory did that. If there are many, close the
   menu and do step 2 again. *It Is the Same*, chosen when no life was lost, thins
   them out too
4. With eight or fewer left they are listed, with what is in each now. Choose the one
   that looks like your lives, then the number to keep it at and a name

The cheat is on, and saved in the `cheats` folder as `NAME (BMAdam).cht`. If nothing
came of it, it was another place: *Delete a Cheat...*, and try the next.

*It Is This Number...* is quicker when the game shows the number: 3 lives, say. Some
games count from 0, so what they show as 3 can be 2 in memory; going down by 1 finds it
either way. A number over 255, such as a score, is in more than one place and is hard
to find like this.

A cheat you found is only there for the same cartridge file or, for the ADAM's programs,
a disk or data pack with the same name. The search looks in the ADAM's own 64K, not in a
memory expander.

### Built into the games

Some games have secrets of their own, and need nothing from this menu. These are from
the [ADAM forum](https://adamarchive.org/smartbasic/forum/viewforumc4f1.html?f=32), and
were tried in BMAdam. The keys are a PC keyboard's: **F11** first makes it hand
controller 1 for the first two.

| Game | What to do | What you get |
|------|------------|--------------|
| *Hard Hat Mack* (data pack) | Press **#** (**+** on the numeric keypad, a gamepad's R) as soon as your man can move | Endless men. On level 3, don't follow the last block down the hole: you get stuck there |
| *Donkey Kong Junior*, revisions 13 and 14 | Where it asks for the number of players, hold both fire buttons (**Space** and left **Alt**) and press **1 3 2 1 2 1 2** on the numeric keypad | It shows its revision. The forum has it as the way to the fifth screen |
| *Jeopardy* | Where it asks "Are you using a question pack?", hold **Ctrl** and press Up, Right, Down, Left | A game about the people who made it |

A game written in SmartBASIC can be stopped with Ctrl+C, and its lines changed.

## The menu

**F12** (or a gamepad's Home, or Select and Start together) opens the menu,
and the machine stops while it's open. The arrow keys (or the D-pad) move,
**Enter** (or A) chooses, **Esc** (or B) goes back, and F12 again closes it.

| Item          | What it has |
|---------------|-------------|
| Cartridge     | Insert a cartridge (it starts), take it out |
| Disks and Data Packs | Disk drives 1 to 4 and data drives 1 and 2: insert, eject, start the ADAM from one, make a blank one. Hard drives 1 and 2: connect, take away, make one |
| Computer Reset | The ADAM starts from its drives, or SmartWriter (a ColecoVision: Reset, switching it off and on) |
| Game Reset    | The cartridge starts |
| Machine       | The reset switches, switching off and on, ADAM or ColecoVision, the Super Game Module, the memory expander, the clock card, the speech synthesizer, the video chip, the 80-column unit, the keyboard as hand controller 1, the printer and the parallel printer card |
| Profiles      | More than one machine on the card: switch, make, rename and delete (see [Profiles](#profiles)) |
| Hand Controllers | What hand controllers 1 and 2 are, and the mouse or a gamepad as a spinner |
| Snapshots     | Save the machine as it is, go back to one, delete one (see [Snapshots](#snapshots)) |
| Cheats        | Endless lives and the like: switch them on and off, find one (see [Cheats](#cheats)) |
| Video         | Screen size, frame lock, resolution (Pi 5), CRT effect, smooth scaling, the disk light, the colours |
| Sound         | Volume, how loud speech is beside the rest, HDMI or the headphone jack |
| Network       | Ethernet or Wi-Fi, the web UI, the clock, FujiNet, the modem |
| About         | Versions, the machine, the display, how fast the emulation runs |
| Reboot, Shut Down | Starts the Pi again, or stops it (switching it off is fine too) |

The menu's last line shows how fast the emulation runs, as a percentage of
the real machine's speed. Under 100% the Pi can't keep up.

BMAdam's settings are kept in `bmadam.cfg`.

## Keyboard

The PC's keyboard is the ADAM's: letters, digits and symbols as on an
American keyboard, and the ADAM's own keys on these (from the keyboard
table in Coleco's ADAM Technical Reference Manual):

| PC key               | ADAM key                                 |
|----------------------|------------------------------------------|
| F1 to F6             | The Smart Keys I to VI                   |
| F7                   | WILD CARD                                |
| F8                   | UNDO                                     |
| F9                   | MOVE/COPY                                |
| F10                  | STORE/GET                                |
| Home                 | HOME                                     |
| Insert               | INSERT                                   |
| Delete               | DELETE                                   |
| End                  | CLEAR                                    |
| Page Down            | PRINT                                    |
| Esc                  | ESCAPE/WP                                |
| Caps Lock            | LOCK (capitals)                          |
| The arrow keys       | The arrows (two at once go diagonally; with Ctrl or Home as on the ADAM) |
| Shift                | SHIFT (with the keys above too)          |
| Ctrl                 | CONTROL (also with 2, 6, `[`, `]`, `\`, `^` and Delete, as in Coleco's table) |
| F11                  | Not the ADAM's: switches the keyboard to hand controller 1 and back |
| Shift+F11            | Not the ADAM's: the 80-column unit's screen, or the ADAM's (see [ADAM or ColecoVision](#adam-or-colecovision)) |
| F12                  | BMAdam's menu                            |
| Shift+F12            | Saves a screen capture (below)           |
| Ctrl+F12             | Saves a snapshot (see [Snapshots](#snapshots)) |

Keys repeat while held, the ones the ADAM's do.

**Shift+F12** saves a screen capture: the ADAM's picture with its border, as
a PNG in the card's `screencaptures` folder, without the display's scaling
and filters. The files are numbered and have the name of the cartridge
running, or else of the disk in drive 1 or the data pack, as in
`000001-buck-rogers.png` (`adam` or `colecovision` without any), and are
never overwritten. A message shows the file's name. The web UI can take them
too, and shows them (see Networking and the web UI).

## Hand controllers

The ADAM and the ColecoVision have two hand controllers, each a joystick
with two buttons and a keypad of 0 to 9, * and #. *Hand Controllers* in
the menu sets what each one is:

- **USB Gamepad 1** or **2**: the left stick or D-pad moves; the buttons
  are below.
- **GPIO Joystick 1** or **2**: a joystick wired to the GPIO header (below);
  its fire button is the left button.

| Gamepad button     | Hand controller                     |
|--------------------|-------------------------------------|
| A                  | The left button                     |
| B                  | The right button                    |
| X, Start           | 1 on the keypad                     |
| Y                  | 2 on the keypad                     |
| L                  | * on the keypad                     |
| R                  | # on the keypad                     |
| Home, Select+Start | BMAdam's menu                       |

The PC's **numeric keypad** is always hand controller 1's keypad (* and
- are *, / and + are #): games ask for a number on it to start.

The PC's keyboard is **hand controller 1** on a ColecoVision, which has
no keyboard, and on an ADAM running a cartridge (after its game reset);
otherwise **F11** switches it (or *Machine*, *Keyboard Is Controller
1*). Then the arrow keys move it, **Space** or **Left Ctrl** is the left
button, **Left Alt** or **Left Shift** the right one, the digits are the
keypad, **-** its * and **=** its #.

As the ADAM's keyboard, the digits, **-** and **=** still press hand
controller 1's keypad keys in games loaded from a disk or data pack, which
ask for a number on the keypad and don't read the keyboard. Programs that
read the keyboard, such as SmartWriter, get only the key.

### The Super Action Controller

Some games, such as *Super Action Baseball*, *Rocky*, *Front Line* and *Spy
Hunter*, are for Coleco's Super Action Controller, which has four buttons and
a speed roller. *Hand Controllers*, *1 Is a Super Action Controller* (or *2
Is*) gives that hand controller the other two buttons. Each profile has its
own setting.

| Super Action Controller | Gamepad  | Keyboard (as hand controller 1) |
|-------------------------|----------|---------------------------------|
| First button            | A        | Space, Left Ctrl                |
| Second button           | B        | Left Alt, Left Shift            |
| Third button            | X        | Z                               |
| Fourth button           | Y        | X                               |
| 1, * and #              | Start, L, R | the digits, - and =          |

The first two are an ordinary hand controller's left and right buttons. The
speed roller is a USB mouse or the gamepad's stick (below).

### The mouse or a gamepad as a spinner

Some ColecoVision games are steered with a wheel or roller, not a stick:
the driving controller's steering wheel, the Super Action Controller's
speed roller, and the roller controller, a trackball. A USB mouse can be
any of them. *Hand Controllers*, *Mouse as a Spinner* sets which:

- **Steering Wheel**: the driving controller, for *Turbo*. Moving the mouse
  left and right steers, and its left button (or hand controller 1's) is the
  pedal. The wheel takes hand controller 1's place, so the keypad and stick
  of the keyboard or gamepad that is hand controller 1 are hand controller
  2's: press **1** to **4** to start, and up and down change gear.
- **Spinner 1** or **Spinner 2**: the speed roller of hand controller 1 or
  2, for games for the Super Action Controller such as *Victory*.
- **Roller Controller**: the trackball, for *Slither*. Left and right turn
  hand controller 1's, up and down hand controller 2's.
- **Not Used** (the default). A spinner interrupts the game's program each
  time it turns, so choose one only for games made for it.

The mouse's left and right buttons are that hand controller's left and
right buttons (hand controller 1's with the wheel or roller controller). *Mouse
Speed* sets how far it turns, and *Spinners Turn the Other Way* is for a game
that goes the wrong way. The hand controller still works as well, for its
stick and keypad. Each profile has its own settings for them.

Without a mouse, a gamepad can be the spinner: *Gamepad as a Spinner* has
**Steering Wheel** and **Roller Controller**, as above, on hand controller 1's
gamepad, and **Spinner**, with which the gamepads of hand controllers 1 and 2
each turn their own. The left stick turns it, faster the further it is pushed,
and the D-pad stays the hand controller's; on a gamepad without a stick the
D-pad turns it. *Gamepad's Turning Speed* sets how fast. In *Turbo* the stick
steers, A is the pedal, and up and down on the D-pad change gear.

**Joysticks on the GPIO header**: set `gpio_joysticks=1` in `cmdline.txt`,
then reboot. The wiring is BMC64's "GPIO Config 1". The pins are active low
(each switch connects the pin to ground) and BMAdam turns on the Pi's
pull-ups:

| Signal | Joystick 1 (GPIO) | Joystick 2 (GPIO) |
|--------|-------------------|-------------------|
| Up     | 17                | 5                 |
| Down   | 18                | 6                 |
| Left   | 27                | 12                |
| Right  | 22                | 13                |
| Fire   | 23                | 19                |

In the menus either GPIO joystick moves the cursor and fire chooses, as a
gamepad's D-pad and A do. Ground is on pins 6, 9, 14, 20, 25, 30, 34 or 39
of the header. These are digital (switch) joysticks, like an Atari-style
stick.

## Display

The ADAM's picture is 256x192 pixels with a border, shown doubled and
filling a 4:3 screen as on a TV. `config.txt` sets the display to 720p at
60 Hz; on a Pi 4 or 5 BMAdam sets it to the ADAM's 59.92 Hz itself (see
[PI4.md](PI4.md)), and each frame is shown on its own display refresh, so
scrolling is smooth. Elsewhere a timer keeps the pace. On a display
narrower than 4:3, such as a 5:4 monitor, the picture is as wide as the
display, with bars above and below. An 80-column unit's picture is 640x500,
light grey on black, or green with the green monitor's colours.

*Video*, *Colours* chooses the TMS9928A's colours: as its data sheet has
them, black and white, stronger ones, or a green monitor's. *Show Disk
Activity* shows a light at the bottom left while a drive is used.

*Video* also has *CRT Effect* and *CRT Curvature*, for the look of an old TV, and
*Smooth Scaling*, for soft pixels instead of sharp ones. These three start with the
next reboot.

## Printer

What the ADAM prints is saved on the card as text files, in the `printouts`
folder: `000001-smartbasic.txt` and so on, numbered and named as the screen
captures are. A message shows the file's name when a printout starts. Get
them from the web UI's *Files*, or from the card.

SmartWriter prints as you type while it is an electronic typewriter (how
the ADAM starts); as a word processor, **PRINT** (Page Down) prints the
page. In SmartBASIC, `PR#1` sends what is shown to the printer too, and
`PR#0` stops it.

A printout ends, and the next one is a new file, after a minute in which
nothing is printed, when the ADAM is reset or switched off, or with
*Machine*, *Start a New Printout*. The file is plain text: underlining and
bold aren't in it, and superscripts and subscripts are on lines of their
own.

*Machine*, *Printer* switches it off. With FujiNet on, the printer is
FujiNet's.

### The parallel printer card

Many ADAMs had a card for an ordinary printer, such as an Epson: Orphanware's,
Micro Innovations' or the one on Eve's SP-1. BMAdam has one too, with a printer
that is always ready. What is printed there is saved in `printouts` as well, in
files of its own. Programs have their own ways to use it:

- **TDOS**: Ctrl+P switches printing on and off, when TDOS was installed for a
  parallel printer (`PAR:`)
- **SmartBASIC 1.2**: `PR#2`, and `PR#0` to stop
- **SmartWriter** and others that know only the ADAM's printer: start Orphanware's
  Fastpatch disk first, then go on from its menu
- Programs that ask for the kind of printer: an Epson, 9 or 24 pins

The text file has only the words, 80 characters to a line, or up to 137 in small
letters.

A page with a **picture**, such as a drawing from PowerPAINT (its PRINT key is
**Page Down**), Simple Painter or SmartPrint Plus, is also saved as a PNG file: the whole page as an Epson would print it,
with its words, bold, wide, italic or small as they were. It is there a few seconds
after the printer stops, and BMAdam says its name. A picture that goes on over several
pages makes a file for each. The files are black and white, 360 dots to the inch, and
print at their own size on a printer of today. A page with
characters that a program drew itself and sent to the printer is saved this way too.
Some programs take minutes for a picture, as on the ADAM.

*Machine*, *Parallel Printer Card* switches it off. It works with FujiNet on too.

## FujiNet

[FujiNet](https://fujinet.online/) gives the ADAM disks, network
services and more from a computer: **FujiNet-PC**, FujiNet's program for a
PC, Mac or Linux machine, built for the ADAM, connects to BMAdam over the
network as it does to other emulators ("Bus over IP"), and its devices
join the ADAM's: its CONFIG program, its disks (from its SD folder or
TNFS servers on the internet), its network devices and the rest.

1. Turn networking on (*Network*, see below) and reboot.
2. *Network*, *FujiNet (FujiNet-PC)*: on (it shows *waiting*, or
   *connected*). The ADAM starts again. The screen shows the address and
   port for FujiNet-PC (`FujiNet: 192.168.1.50:9997`): the port is
   *FujiNet Port*, 9997 by default, FujiNet-PC's own default.
3. In FujiNet-PC's `fnconfig.ini`, turn Bus over IP on with that address
   and port:

   ```
   [BOIP]
   enabled=1
   host=192.168.1.50
   port=9997
   ```

   and start FujiNet-PC. When it connects ("FujiNet connected"), the ADAM
   starts again and boots FujiNet's CONFIG, where its hosts and disks are
   chosen, and a disk mounted is started with *Quick Boot* (Smart Key VI).

To choose other disks later, restart FujiNet-PC (*Restart* on its web page, then
*Confirm*), and once it has connected do a computer reset: CONFIG starts again. A
computer reset alone starts the same disk. FujiNet has disk drives only, so a data
pack that reads the ADAM's data drive, as *Buck Rogers* does, shows a black
screen: use BMAdam's own data drives for those.

The drives BMAdam has a disk or data pack in stay BMAdam's; an empty one
is left to FujiNet, for its disks there. On a ColecoVision there is no
FujiNet (it has no AdamNet).

## The modem

Coleco's ADAMLink modem is in the ADAM, and calls over the network: programs
for it dial a number, as they did, and BMAdam connects to the bulletin board on
the internet that your phone book has under it. ADAMLink II works this way;
MADAM7, Kermit-80 and *Modem Chess* are for the same modem.

1. Turn networking on (*Network*, see below) and reboot.
2. *Network*, *Modem (ADAMLink)*, *Add a Number*: a number of your choice
   (`555-1234`), the board's address and port (`bbs.example.com:23`), and a name.
   *Its Screens* is explained below.
3. Start ADAMLink II from its disk (*Telecommunicator*): *Enter Number* (F1), type
   the number, and *Dial* (F6). It
   dials in pulses, as on a rotary telephone, so this takes some seconds, and
   BMAdam waits 2.5 more for another digit. It says when it calls, when it has
   connected, and when the other end hangs up.
4. During a call ADAMLink II hides its Smart Keys: WILD CARD (F7) brings them
   back, and *Hangup* is then F2.

The phone book is `phonebook.txt` in the card's top folder, with a line for each
number (100 at most). Once it is there, the web UI can change it (*Files*, *Edit*).
BMAdam reads it at each call, so there is no need to reboot:

```
# number  address:port          name
555-1234  bbs.example.com:23    The Example BBS
555-2000  192.168.1.20:6400/raw A computer here
```

The port is 23 without one. Boards speak telnet, which BMAdam takes care of;
`/raw` after the port leaves every byte as it is, for a computer that doesn't.

Many boards draw their screens for a PC, with ANSI codes for the colours and the
cursor, and a PC's characters for pictures and frames. ADAM programs show those
as nonsense. *Its Screens* when adding a number, or a word after the port in
`phonebook.txt`, says what to do:

| In the phone book | Its Screens | For |
|---|---|---|
| `bbs.example.com:23` | As It Comes | Boards that send only text |
| `bbs.example.com:23/text` | Plain Text | The ADAM's own screen, as in ADAMLink II: the codes and drawings are taken out, and a screen arrives much sooner |
| `bbs.example.com:23/ansi` | ANSI | The 80-Column Unit: the board's own layout, with its frames and pictures, in one colour |

Both change every byte that comes, so use a number without them (or with `/raw`)
to download files. They can be combined, as in `:6400/raw/text`.

For `/ansi`, start TDOS in 80 columns (see
[ADAM or ColecoVision](#adam-or-colecovision)) and use a program that passes
the codes on, such as Kermit-80 4.03 for the ADAMLink modem: `SET PARITY NONE`,
`CONNECT`, Ctrl+] and then D, and the number. (Its help calls that key `^[`.) MADAM7
leaves the codes out, so use `/text` with it.

An IP address can be dialled without the phone book, as twelve digits
(`192168001020`), and the port as five more (`06400`).

*Speed* is 300 bits a second, as the modem had, or up to 9600: programs work with
that as well, only faster. *Hang Up* ends a call. *Modem at 5EH* takes the modem
out of the ADAM, or puts it back. The modem only calls; it can't be called. A program that uses the ADAM's own 32 or 36 columns shows a
board made for 80 as well as it can. A ColecoVision has no modem.

## Networking and the web UI

BMAdam can join your network over Ethernet or Wi-Fi and serve a web page
for managing the SD card from any browser on the same network, so files can
be copied to and from the Pi without taking the card out. It is the web UI
from BMC64.

Turn it on in the menu's *Network*. For Ethernet, set *Network* to Ethernet
and reboot. For Wi-Fi, choose *Scan for Wi-Fi Networks*: the first time,
it offers to switch Wi-Fi on and reboot; after that it lists the networks
it can hear, strongest first. Pick yours: it fills in *Wi-Fi Network*, and
if the network needs a password, *Wi-Fi Password* is next. Then reboot.
Set *Wi-Fi Country* to your two letter country code too; it decides which
channels are allowed. A hidden network can be typed in under *Wi-Fi
Network* instead. Or, in `cmdline.txt` (on the same single line as the
other options):

- Ethernet: `network=ethernet`
- Wi-Fi: `network=wifi`, and copy `wpa_supplicant.conf.example` to
  `wpa_supplicant.conf` in the root of the card with your network's name,
  password and country.

Wi-Fi needs the files in the `firmware` folder, which `build_sdcard.sh` puts
there.

Once the Pi has an address, it is shown at the bottom of the screen for a
few seconds (`Web UI: http://192.168.1.50/`) and written to the log.
Open that address in a browser.

The web UI has:

- **Dashboard**: the Pi's model, address, uptime, temperature, power and
  throttling warnings and free space on the card. Buttons to **Restart**
  the machine (as switching it off and on), **Reboot** BMAdam, **Shut
  Down** (the Pi halts; switch it off, then on again to restart; a Pi 400
  switches itself off, and its power key starts it again), and **Disable
  Web UI** until the next reboot. *Drives and Cartridge* shows what is in
  the disk drives, the data drives and the cartridge slot, with a button to
  eject each (ejecting the cartridge switches the machine off and on).
- **Profiles**: switch the machine to another profile, make a new one,
  rename and delete them (see [Profiles](#profiles)).
- **Screen Captures**: the pictures Shift+F12 and the Dashboard's **Take
  Screen Capture** saved, as a list or a gallery: view, download or delete
  them.
- **Update**: installs a BMAdam release zip that you downloaded (see
  [UPDATER.md](UPDATER.md)).
- **Files**: browse the SD card and USB sticks (a button for each drive
  while a stick is plugged in; reload the page after plugging one in);
  upload (or drag and drop) files into a folder, download, rename, delete,
  and create folders. Clicking a disk image or data pack **starts it**: it
  goes in disk drive 1 (or data drive 1) and the ADAM starts from it; a
  cartridge goes in the slot and starts. **Insert in Drive 1** to **Drive
  4** in a disk image's *Actions* menu, or **Insert in Data Drive
  1** or **2** in a data pack's, puts it in while the ADAM goes on running
  (one that is in another drive is moved).
  `cmdline.txt`, `config.txt`, `bmadam.cfg` and
  `wpa_supplicant.conf` can be **edited** in the browser; changes take
  effect after a reboot, and the previous version is kept as `.bak`. So can
  the modem's `phonebook.txt`, which needs no reboot.

Uploads can't overwrite `cmdline.txt`, `config.txt` or `wpa_supplicant.conf`
(edit them instead), or anything in `firmware`. Everything else, including
the kernels, can be replaced, so a new build of BMAdam can be uploaded and
started with **Reboot**. A mistake in `cmdline.txt` or `config.txt` can stop
the Pi starting, and then needs the card in a computer (the `.bak` copy
makes that easy).

The web UI is open to anyone on your network. To protect it with a PIN, set
`webui_pin=1234` in `cmdline.txt`; the browser then asks for a user name
(anything) and the PIN. To network without the web UI, set `webui=0`.

The network also sets the Pi's clock, so files saved on the card get the
right date and time. Set `timezone` to your offset from UTC in minutes, for
example `timezone=600` for UTC+10. The menu's *Network* shows the time next
to *Sync Time Now*, or *Not set* until the network has given it. BMAdam
asks every 15 minutes, or 5 minutes after it got no answer; *Sync Time Now*
asks at once.

## Options

`cmdline.txt` is a single line of `name=value` options separated by spaces.
BMAdam's menu saves the options it changes to `bmadam.cfg`, one
`name=value` per line, and those win over `cmdline.txt`. Either file can be
edited from the web UI.

| Option              | Values                       | Default  | What it does |
|---------------------|------------------------------|----------|--------------|
| `colecovision`      | `0`, `1`                     | `0`      | A ColecoVision instead of an ADAM (Machine) |
| `sgm`               | `0`, `1`                     | `1`      | The Super Game Module, on an ADAM too (Machine) |
| `memory_expander`   | `64`, `256`, `512`, `1024`, `2048` | `64` | The ADAM's memory expander, in K (Machine) |
| `expansion_rom`     | path                         | none     | The ADAM's expansion ROM (Machine) |
| `clock`             | `0`, `1`                     | `1`      | The ADAM's Eve clock card (Machine) |
| `synthesizer`       | `0`, `1`                     | `1`      | The ADAM Speech Synthesizer (Machine) |
| `video_chip`        | `tms9928a`, `f18a`           | `tms9928a` | The video chip (Machine) |
| `modem`             | `0`, `1`                     | `1`      | The ADAM's ADAMLink modem (Network, Modem) |
| `modem_speed`       | 300 to 9600                  | `300`    | Its speed, in bits a second (Network, Modem, Speed) |
| `columns80`         | `none`, `orphanware`, `eve`  | `none`   | The ADAM's 80-column unit (Machine) |
| `cartridge`         | path                         | none     | The cartridge in the slot |
| `disk1` to `disk4`  | path                         | none     | The disks in disk drives 1 to 4 |
| `datapack`, `datapack2` | path                     | none     | The data packs in data drives 1 and 2 |
| `harddisk1`, `harddisk2` | path                    | none     | The ADAM's hard drives 1 and 2 |
| `keyboard_controller` | `0`, `1`                   | `0`      | The keyboard is hand controller 1 (F11) |
| `fujinet`           | `0`, `1`                     | `0`      | FujiNet-PC can connect (Network, FujiNet; see FujiNet) |
| `fujinet_port`      | 1 to 65535                   | `9997`   | The port FujiNet-PC connects to (Network, FujiNet Port) |
| `joy1`, `joy2`      | `pad1`, `pad2`, `gpio1`, `gpio2`, `none` | `pad1`, `pad2` | What hand controllers 1 and 2 are (Hand Controllers) |
| `super_action1`, `super_action2` | `0`, `1`        | `0`      | Hand controller 1 or 2 is a Super Action Controller (Hand Controllers) |
| `mouse`             | `none`, `wheel`, `spinner1`, `spinner2`, `roller` | `none` | The USB mouse as a spinner (Hand Controllers, Mouse as a Spinner) |
| `mouse_speed`       | `slow`, `normal`, `fast`     | `normal` | How fast it turns (Mouse Speed) |
| `mouse_reverse`     | `0`, `1`                     | `0`      | Mouse and gamepad turn the other way (Spinners Turn the Other Way) |
| `pad_spinner`       | `none`, `wheel`, `spinner`, `roller` | `none` | A gamepad as a spinner (Hand Controllers, Gamepad as a Spinner) |
| `pad_speed`         | `slow`, `normal`, `fast`     | `normal` | How fast it turns (Gamepad's Turning Speed) |
| `printer`           | `0`, `1`                     | `1`      | What is printed is saved in `printouts` (Machine, Printer) |
| `printer_card`      | `0`, `1`                     | `1`      | The parallel printer card, saved in `printouts` too, pictures as PNG files (Machine) |
| `aspect`            | number                       | `1.0`    | Multiplies the width of the picture |
| `disk_activity`     | `0`, `1`                     | `1`      | The disk light (Video, Show Disk Activity) |
| `scale`             | 0.1 to 1.0                   | `1.0`    | Height of the picture as a fraction of the screen (Video, Screen Size; less for a TV that cuts off the edges) |
| `smooth`            | `0`, `1`                     | `0`      | Bilinear filtering instead of sharp pixels |
| `crt_shader`        | `0`, `1`                     | `0`      | CRT look (scanlines) from BMC64 |
| `crt_curvature`     | `0`, `1`                     | `0`      | With `crt_shader`, a curved screen |
| `crt_gpu`           | `0`, `1`                     | `1`      | Pi 4 and 5: the 3D GPU draws the smooth and CRT pictures; `0` has the ARM draw them (see [PI4.md](PI4.md)) |
| `resolution`        | `auto`, `1920x1080`, `1280x720` | `auto` | Pi 5 only, with `video_driver=kms`: the display's resolution; `auto` keeps the one the firmware chose (the Pi 5's firmware ignores `hdmi_mode`) |
| `video_driver`      | `kms`, `hvs`, `firmware`     | `kms`    | Pi 4 and 5: `kms` runs the display at the ADAM's rate; `hvs` leaves the mode set in `config.txt`; `firmware` uses the firmware's framebuffer, if the others give trouble (see [PI4.md](PI4.md) and [PI5.md](PI5.md)) |
| `vsync`             | `auto`, `on`, `off`          | `auto`   | Each frame on its own display refresh (`auto`: when the display runs within 2% of 59.92 Hz) |
| `palette`           | `0` to `3`                   | `0`      | The colours (Video, Colours): the data sheet's, black and white, strong, green monitor |
| `volume`            | 0 to 100                     | `100`    | Sound volume |
| `speech_volume`     | 0 to 200                     | `100`    | How loud speech is beside the other sound, in per cent (Sound, Speech Volume) |
| `sound`             | `0`, `1`                     | `1`      | Sound |
| `audio_out`         | `auto`, `hdmi`, `headphones` | `auto`   | Where the sound goes (`auto`: HDMI, or the headphone jack if the display takes no sound) |
| `audio_buffer_ms`   | 20 to 500                    | `60`     | Sound buffer; raise it if the sound breaks up (at least 40 on the Pi 5 and 32 on the Pi 4: a shorter one is raised to that, as their HDMI sound takes whole blocks) |
| `task_time_us`      | microseconds                 | `1000` (Pi 4 and 5), `0` (older) | The least time the network, Wi-Fi and the web UI get each frame; `0` is one turn a frame |
| `gpio_joysticks`    | `0`, `1`                     | `0`      | Joysticks on the GPIO header |
| `enable_logging`    | `off`, `uart`, `file`        | `off`    | Where the log goes (see Logging) |
| `network`           | `off`, `ethernet`, `wifi`    | `off`    | Networking (see Networking and the web UI) |
| `webui`             | `0`, `1`                     | `1`      | Web UI when networking is on |
| `webui_pin`         | digits                       | none     | PIN for the web UI |
| `timezone`          | minutes east of UTC          | `0`      | Time zone for the network clock |
| `usbpowerdelay`     | milliseconds                 | Circle's | Circle: wait for USB devices to power up (by default 300 ms, 510 ms behind a hub) |

## Logging

BMAdam logs what it is doing, which helps when something doesn't work:
the version, the display and sound set up, the ROMs found, the machine,
the media in the drives, devices coming and going, network status, the modem's
calls, and each printout, with the printer it is from (`ADAM printer:` or
`Parallel printer:`). Choose where it goes with `enable_logging` in
`cmdline.txt`:

- **Off** (the default, also when `enable_logging` isn't set): no log.
- **UART**: the serial port, GPIO14 TX and GPIO15 RX at 115200 baud
  (all boards, the Pi 5 too). Needs a USB serial adapter.
- **File**: the serial port, and `bmadam.log` in the root of the SD
  card. The file starts with what was logged since boot, is written to the
  card every few seconds (and is complete after a crash, a hang or
  switching off), and starts again at boot once it is over 1 MB. Download
  it from the web UI's file manager to send with a bug report. Writing it
  costs a little time, so switch it off once you have what you need.

## Troubleshooting

**It says the ROMs are missing**: copy them to the `roms` folder (see
[ROMS.txt](ROMS.txt)) and reboot. The log (see Logging) lists the ROMs it
found.

**The ADAM starts SmartWriter, not the disk**: the disk has nothing to
start (a data disk), or isn't an ADAM disk image. *Disks and Data Packs*
shows what is in each drive.

**A game asks for a number and the keyboard does nothing**: games read the
hand controller's keypad, which the digits press (above); a gamepad's X and
Y are 1 and 2.

**The modem doesn't connect**: the message says why. *isn't in phonebook.txt*: the
number dialled has no line there. *No network for the modem*: turn networking on
(*Network*) and reboot. *can't be found*: the address is wrong, or the
Pi has no internet. *doesn't answer*: the board is down, or the port is wrong. A
board that hangs up at once may have its line in use; try later.

**A bulletin board's screens are full of nonsense**: it draws with ANSI codes. Give
its number `/text`, or `/ansi` with the 80-column unit (see
[The modem](#the-modem)).

**The game doesn't turn with the mouse or gamepad**: choose the right one of
*Mouse as a Spinner* or *Gamepad as a Spinner* for the game (*Turbo*: Steering
Wheel, *Victory*: Spinner 1 or Spinner, *Slither*: Roller Controller). It is
*Not Used* until you do.

**A program doesn't speak**: `al2.bin` has to be in the `roms` folder (see
[ROMS.txt](ROMS.txt)), and *Sound*, *Speech Volume* not *Off*. Some programs come in
one version for Eve's card and one for the ADAM Speech Synthesizer; BMAdam has
both cards.

**No picture**: uncomment `hdmi_safe=1` in `config.txt`. If that works, your
display doesn't accept 720p at 60 Hz; try another `hdmi_mode`.

**No sound over HDMI**: try `hdmi_drive=2` in `config.txt`, or
`audio_out=hdmi` in `cmdline.txt`.

**Sound breaks up, or the menu's speed line is under 100%**: the Pi can't
keep up. Try a faster Pi, and for the sound alone, raise `audio_buffer_ms`
in `cmdline.txt`, e.g. to 100.

**The keys type the wrong characters**: the keyboard map is for a US
layout PC keyboard (see Keyboard).

**The TV cuts off the top and bottom of the picture or the menu**: many TVs
enlarge the picture and crop its edges (overscan). Make *Video*, *Screen
Size* smaller (90% usually does), or turn overscan off on the TV ("Just
Scan", "Screen Fit" or "1:1").

**Keyboard or gamepad not working**: unplug it and plug it in again;
devices can come and go while the emulator runs. Some keyboards need a
longer `usbpowerdelay` (add `usbpowerdelay=1000` to `cmdline.txt`).

**8BitDo M30 2.4G buttons are wrong**: its receiver can be left in Switch
mode, where it acts as a Switch Pro controller. With the pad connected,
hold Home (the heart) and D-pad Down for 5 seconds until the LEDs flash; it
goes back to its own mode and keeps it.
