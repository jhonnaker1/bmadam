# Changelog

## 0.11.0 – 2027-01-02

- OpenAdam: BMAdam for macOS, Windows and Linux, in a window (`docs/OPENADAM.md`)
- Opcode's Super Game Cartridges, the board of its later games for the Super Game
  Module, as well as MegaCarts. The scores and options a game keeps in its cartridge are
  saved in the card's `saves` folder. Tried on a Pi 5 with a test cartridge, not yet
  with a game
- Snapshots of 0.8.0 to 0.10.0 still open

## 0.10.0 – 2026-12-31

- Expansion ROMs for the ADAM's second slot (Machine, Expansion ROM), of up to
  32K: with a hard drive's boot ROM the ADAM starts from its hard drive with no
  disk in, and SmartBASIC can be in ROM. None comes with BMAdam
- Cheats (in the menu): endless lives, time or fuel, from RetroArch's cheat files for
  ColecoVision cartridges (yours, in the card's `cheats` folder; none comes with
  BMAdam), or found with *Find a Cheat* in any cartridge, disk or data pack: lose a life,
  say that the number went down, and it finds where the game keeps it
- The web UI edits the modem's phone book, `phonebook.txt`, with no reboot
- Snapshots of 0.8.0 and 0.9.0 still open
- Fixed: the last lines of the help in the *Machine* and *Hand Controllers* menus were
  off the screen. A menu that is too long, as with a full phonebook, now scrolls to
  its end

## 0.9.0 – 2026-12-31

- Coleco's ADAMLink modem (Network, Modem): ADAMLink II and other programs for it
  dial a number from your phone book, `phonebook.txt`, and are connected to a
  bulletin board on the internet
- Boards that draw with ANSI codes and a PC's characters: as plain text for the
  ADAM's own screen (`/text` in the phone book), or as they are meant to look, in
  one colour, on the 80-column unit (`/ansi`), whose terminal now does ANSI codes
- A gamepad's stick, or its D-pad, can be the steering wheel, speed roller or
  roller controller (Hand Controllers, Gamepad as a Spinner)
- *Speech Volume*, in the Sound menu: how loud the speech cards are beside the rest
- The log says which of the two printers a printout is from
- Snapshots of 0.8.0 still open

## 0.8.0 – 2026-12-31

- Snapshots: Ctrl+F12, or *Snapshots* in the menu, saves the machine as it is
  on the card, to go on from there later, with its cartridge, disks and
  settings
- A parallel printer card for the ADAM (Machine, Parallel Printer Card), as many
  had for an Epson: what TDOS, SmartBASIC 1.2 and other programs print to it is
  saved as text in the `printouts` folder too, and pages with pictures (PowerPAINT,
  Simple Painter) or characters of the program's own as PNG files
- PowerPAINT lists the files on its disk instead of saying "missing media": the
  drives take only the lower half of a block's number, as the ADAM's do
- F18A video (Machine, Video Chip): Matthew Hagerty's replacement for the
  TMS9928A, with 80 columns, 64 colours of 4096, better sprites and a processor
  of its own, for the ADAM and the ColecoVision. CP/M 3.0a, *CGAnabalt* and
  *Domino Man* are for it; everything else runs as before. It is Troy Schrapel's
  pico9918-core. The TMS9928A stays the default

## 0.7.0 – 2026-12-30

- The ADAM Speech Synthesizer, Eric Pearson's design sold by Lundy
  Electronics, for the ADAM and the ColecoVision (Machine, Speech
  Synthesizer): ADAMtalk, *Beyond Trek*, *Chess Champ* and other programs
  changed for it speak. It needs `al2.bin` in the `roms` folder, as the clock
  card's speech does
- Speech is louder, the clock card's too: it was hard to hear beside music

## 0.6.0 – 2026-12-30

- Hard drives for the ADAM: one or two, on Micro Innovations' IDE card, for AJM
  Software's hard disk system and TDOS (not included). *Disks and Data Packs*,
  *Hard Drive 1* or *2* connects an image (`.hdd`) or makes a new one of 20 or
  40 MB. The user guide has how to set one up

## 0.5.0 – 2026-12-29

- The Super Action Controller's third and fourth buttons, for *Super Action
  Baseball*, *Rocky*, *Front Line*, *Spy Hunter* and others (Hand
  Controllers, 1 Is a Super Action Controller): X and Y on a gamepad, Z and X
  on the keyboard
- Bigger memory expanders for the ADAM: 256K, 512K, 1MB or 2MB instead of
  64K (Machine, Memory Expander), for programs that know them: TDOS,
  versions of CP/M changed for them, PowerPAINT
- A clock for the ADAM: the one on Eve Electronics' SS-CC card, with the
  network's time, for TDOS and other programs that look for it (Machine,
  Clock Card)
- Speech for the ADAM, from the same card, for Eve's programs, ADAMtalk and
  others. It needs the ROM of the card's speech chip (`al2.bin`) in the `roms`
  folder; `roms/README.txt` says where it is from
- 80 columns: Orphanware's 80-column unit or Eve's VD-MB (Machine, 80-Column
  Unit), for TDOS and other programs made for them. The picture changes to it
  when a program uses it, and Shift+F11 switches by hand
- New blank disks (160K, 320K, 720K) and data packs, ready to save to, for the
  ADAM's own programs or for CP/M (Disks and Data Packs, a drive, New Blank
  Disk; or *New disk* on the web UI's Files page)
- adamcore e8fda75: the buttons, the memory expanders, the clock and speech
  card and the serial cards behind the 80-column units are part of adamcore,
  thanks to Thomas Cherryhomes

## 0.4.0 – 2026-12-27

- The printer: what the ADAM prints is saved as text files in the card's
  `printouts` folder, from SmartWriter, SmartBASIC and the rest (Machine,
  Printer). With FujiNet on, the printer stays FujiNet's
- The USB mouse as a spinner, for games made for the steering wheel, the
  Super Action Controller's speed roller or the roller controller (Hand
  Controllers, Mouse)
- Fixed: the digits typed on the keyboard came twice in SmartWriter,
  SmartLOGO and other programs that read hand controller 1's keypad as well
- A worn key that presses twice at once types one letter
- A second data pack drive: Data Drive 2 in the menu and the web UI, and
  `datapack2=` in the settings
- Fixed: programs that read a hand controller's whole byte, such as Coleco's
  ADAM checkout program, never saw its fire buttons
- adamcore d4984a1: the spinners, the printer and the hand controller fix
  are part of adamcore, thanks to Thomas Cherryhomes

## 0.3.0 – 2026-12-26

- The Z80 waits one clock on every instruction fetch, as Coleco's manuals
  show the ADAM and ColecoVision do. Games and programs ran slightly too
  fast without it: the wait takes about a tenth of the processor's time
  (written for BMAdam, now part of adamcore)
- adamcore d7f2098: BMAdam's four changes to it (the disk and data pack
  drives, the empty keyboard, the control ports, the Super Game Module on
  an ADAM) are now part of adamcore, thanks to Thomas Cherryhomes, so
  BMAdam no longer patches it. Nothing works differently
- A program that asks for the second data pack drive is told there is none.
  It got the data pack in the one drive, and would have saved over it. Also
  in adamcore now
- Control with 2, 6, `]`, `\`, `^` and Delete sends the codes in the table
  of Coleco's ADAM Technical Reference Manual

## 0.2.0 – 2026-12-25

- Profiles: more than one ADAM or ColecoVision on the card, each with its
  own cartridge, disks, data pack, hand controllers and colours. Made,
  switched, renamed and deleted in the menu (Profiles) and on the web UI's
  new Profiles page. Switching starts the machine again; the Pi doesn't
  reboot (from BMTI994A and BMTRS80, after BMA800XL and BMC64)
- An updater: BMAdam installs a release zip itself, from the web UI's
  Update page or copied to the card as `bmadam-update.zip`. It keeps the
  files you changed, backs up what it replaces and survives a power cut
  (docs/UPDATER.md; from BMC64 and BMA800XL, through BMTRS80)
- The web UI changes disks, data packs and cartridges: Insert in Drive 1
  to 4 or the Data Drive in the Files page's Actions, and the Dashboard
  shows what is in the drives and the cartridge slot, with Eject. Until
  now it could only start one. A disk in another drive is moved (from
  BMAtariST; the data drive and cartridges are new)
- Screen captures: Shift+F12, or Take Screen Capture in the web UI, saves
  the ADAM's picture as a PNG in the card's screencaptures folder. The web
  UI's new Screen Captures page lists them or shows them as a gallery, to
  view, download and delete (from BMA800XL 2.0, through BMAtariST)
- Disks, data packs and cartridges with long names are remembered:
  a path of more than 71 characters, as many of TOSEC's are, was in the
  drive until the Pi was switched off, and then forgotten
- FujiNet: data lost on the way (Wi-Fi) is sent again after 0.3 s, not 1 s,
  and a reboot or shut down closes the connection, so FujiNet-PC knows at
  once (both from BMCoco)
- The menu's Network page shows the network clock's time, or that it isn't
  set, and Sync Time Now asks at once (from BMA800XL 2.0)
- Changing a Wi-Fi setting in the menu keeps a Wi-Fi key of 64 hex digits
  (it was cut to 63 and put in quotes, which broke Wi-Fi) and a password
  with a " in it
- USB sticks can be exFAT, as those over 32 GB are sold (from BMDOS). The
  SD card is still FAT32
- Folders with many files should open faster in the menu's file browser:
  what was read from the card or a USB stick is kept, up to 4 MB (from
  BMAmiga, through BMTRS80)
- Data packs are read and written a block (1 KB) at a time, not in two
  halves, each a wait for the card; cartridges are read in one piece (from
  BMAmiga)
- Pi 5: Ethernet on boards of revision 1.7 and later, which have another
  network chip (from Circle's develop branch)
- Pi 4 and 5: a frame that is late for the display is shown without waiting
  for the next refresh too. Three picture buffers instead of two, and three
  display lists (from BMAtariST)
- The picture keeps its shape on a display narrower than it, such as a 5:4
  monitor (1280x1024): it was squashed to the display's width. On the Pi 3
  and older a smaller Screen Size now narrows the picture as well as
  shortening it
- The CRT effect's scanlines no longer vanish on displays of more than 1080
  lines, or curved and smooth without the GPU (from BMMacintosh)
- Requests to the firmware from two cores can't mix up their answers, such
  as the Pi 5's fan reading a wrong temperature (from BMDOS, and in Circle
  since)
- From Circle's develop branch: Circle's timer can't lose a tick and stop
  for up to 72 minutes; keyboards and gamepads behind a USB hub can't
  freeze USB (Pi Zero, 2 and 3); a late refill can't overwrite the HDMI
  sound being played; unplugging a USB device can't stop the Pi 4 and 5;
  and a USB device BMAdam has no use for keeps its address
- The web UI's green and red buttons have their colours again

Tested on a Raspberry Pi 5 8GB, in a short run: Buck Rogers from a data
pack, 1942 (a MegaCart) as a cartridge, a screen capture, making a profile
and Wi-Fi. Only in the PC tests so far: saving to a disk or a data pack
with this version, starting with another profile, the updater, and FujiNet.
Not tried: Ethernet on a Pi 5 of revision 1.7, exFAT USB sticks, and the Pi
Zero, 2, 3 and 4 kernels, which build.

## 0.1.0 – 2026-11-29

The first BMAdam: adamcore on the Pi, from BMTRS80 0.1.0 and BMTI994A's
frame by frame front end. Thanks to Thomas Cherryhomes for adamcore, the
emulator it runs, and for FujiNet.

- The Coleco ADAM and the ColecoVision (with or without the Opcode Super
  Game Module), with adamcore (Thomas Cherryhomes, GPL 3) built from its
  submodule
- Disk drives 1 to 4 and the data drive, which adamcore leaves to a
  FujiNet, served from image files on the card by BMAdam's patch to it
  (`adamcore_block_devices_patch.diff`): `.dsk` disk images (5:1
  interleaved sectors, as ADAM emulators and FujiNet keep them) and `.ddp`
  data packs, read and written; the computer reset starts the ADAM from
  them, or SmartWriter
- ColecoVision cartridges, up to 1 MB with MegaCart bank switching
- The Super Game Module on an ADAM too (its sound chip; the ADAM has the
  memory): Adventure Island said it needed one on the first Pi 5 run
- The keyboard is hand controller 1 while an ADAM runs a cartridge, and
  as the ADAM's keyboard its digits press the keypad too: on the first Pi
  5 run, games asking for a number on the keypad got nothing from it
- More fixes to adamcore, as patches: the ADAM decodes its control ports
  by their top bits (the Cartsoft disks switch memory through port 78h),
  and the keyboard answers "no key" (ADAMLink II waited for a key before
  showing anything); a 256K `.dsk` is a data pack and read as one
  (Evolution, Smart Filer)
- The ADAM's keyboard from the ADAM Technical Reference Manual's key
  table: the Smart Keys on F1 to F6, its other keys on F7 to F10 and the
  editing keys, repeating as the table says
- The hand controllers on USB gamepads (the keypad on the buttons), GPIO
  joysticks and the numeric keypad; the keyboard as hand controller 1
  (F11, always on a ColecoVision)
- FujiNet: FujiNet-PC connects to BMAdam over the network ("Bus over IP",
  adamcore's own link, on the host's TCP connections with BMApple2's
  listening) and its devices join the ADAM's; BMAdam's empty drives are
  left to it (Network, FujiNet). Tried in the PC simulator with
  FujiNet-PC 1.6 for the ADAM: its CONFIG boots, lists its SD folder,
  mounts a disk and starts it
- The ROMs under the ADAM emulators' names or MAME's
- The menu, web UI, USB sticks, Pi 4 and 5 display drivers and the rest
  from BMTRS80 and BMTI994A
- PC simulator tests: without ROMs, and with the user's ROMs and software
  (SmartWriter, CP/M saving a file, a data pack, cartridges, a MegaCart)

Tested on a Raspberry Pi 5 8GB: SmartWriter; CP/M, SmartBASIC, 2010 and
Dragon's Lair from disk; Buck Rogers from a data pack; Donkey Kong, War
Room, Asteroids, 1942 and Adventure Island (both MegaCarts) as cartridges,
on an ADAM and on a ColecoVision with the Super Game Module; a USB
gamepad; Wi-Fi and the web UI. FujiNet only in the PC simulator, with
FujiNet-PC. The Pi Zero, 2, 3 and 4 kernels build but haven't been tried.
