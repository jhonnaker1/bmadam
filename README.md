# BMAdam

BMAdam is a bare metal Coleco ADAM and ColecoVision emulator for the
Raspberry Pi. It runs [adamcore](https://github.com/tschak909/adamcore),
Thomas Cherryhomes's emulator core, directly on the hardware, with no Linux
underneath, the same way [BMC64](https://github.com/randyrossi/bmc64) does
for the Commodore 64,
[BMA800XL](https://github.com/aminch/bma800xl) for the Atari 800XL,
[BMCoco](https://github.com/jhonnaker1/bmcoco) for the Tandy Color Computer,
[BMApple2](https://github.com/jhonnaker1/bmapple2) for the Apple II,
[BMAtariST](https://github.com/jhonnaker1/bmatarist) for the Atari ST,
[BMTI994A](https://github.com/jhonnaker1/bmti994a) for the TI-99/4A and
[BMTRS80](https://github.com/jhonnaker1/bmtrs80) for the TRS-80.

**OpenAdam** is the same emulator for macOS, Windows and Linux, in a window: see
[docs/OPENADAM.md](docs/OPENADAM.md).

BMAdam is based on BMTRS80 and BMTI994A, which come from BMAtariST,
BMApple2 and BMCoco, which is based on
[BMA800XL](https://github.com/aminch/bma800xl) by Adam Minchinton, which is
based on [BMC64](https://github.com/randyrossi/bmc64) by Randy Rossi. The
emulator is adamcore; the kernel, display, sound, network and web UI come
from those projects.

**Thanks to [Thomas Cherryhomes](https://github.com/tschak909)**, whose
[adamcore](https://github.com/tschak909/adamcore) is the emulator BMAdam
runs: a clean-room Coleco ADAM and ColecoVision core written from Coleco's
documentation, which made this port possible. Thomas Cherryhomes also
started [FujiNet](https://fujinet.online/), whose FujiNet-PC BMAdam
connects to.

BMAdam wouldn't be possible without the work behind the open source
projects it builds on. Thanks to their authors and contributors for making
it available; see the [third-party](docs/THIRD_PARTY.md) acknowledgements.

- Emulates the **Coleco ADAM** (EOS, SmartWriter, and what starts from its
  drives) and the **ColecoVision**, each with or without the Opcode Super
  Game Module, with adamcore's Z80, TMS9928A video and SN76489 sound
- Disk drives 1 to 4 (`.dsk` images) and data drives 1 and 2 (`.ddp`
  data packs), read and written as the ADAM does: the computer reset starts the
  ADAM from them, as the real one does, or SmartWriter
- One or two hard drives (`.hdd` images) on Micro Innovations' IDE card, for AJM
  Software's hard disk system and TDOS
- ColecoVision cartridges (`.col`, `.rom`, `.bin`), including the big
  bank switched (MegaCart) homebrew games up to 1 MB, and Opcode's Super Game
  Cartridges, with the scores they save
- Disks, data packs and cartridges on the SD card or on up to three USB
  sticks (exFAT or FAT)
- USB keyboards as the ADAM's keyboard (F1 to F6 its Smart Keys); USB
  gamepads or joysticks wired to the GPIO header as the hand controllers,
  with the keypad on the gamepad's buttons or the numeric keypad; or the
  keyboard as hand controller 1 (F11)
- The Super Action Controller's third and fourth buttons, and a USB mouse or
  a gamepad's stick as the steering wheel, speed roller or roller controller of
  the games made for one
- The ADAM's add-ons: memory expanders up to 2 MB, Eve Electronics' clock
  and speech card, the ADAM Speech Synthesizer (for a ColecoVision too), and
  80 columns with Orphanware's unit or Eve's
- The ADAM's expansion ROM: a hard drive's boot ROM, which starts the ADAM from its
  hard drive with no disk in, or SmartBASIC in ROM (yours; none is included)
- Coleco's ADAMLink modem: ADAMLink II dials a number and is connected to a
  bulletin board on the internet, shown as plain text or, in 80 columns, as it
  was drawn
- The F18A video chip in place of the TMS9928A, for the software that needs one
- New blank disks and data packs, made from the menu or the web UI, and hard
  drives, from the menu
- What the ADAM prints, on its own printer or a parallel printer card, saved as
  text files on the card, and printed pictures as PNG files
- Profiles: more than one ADAM or ColecoVision on the card, each with its
  own cartridge, disks and controllers, switched without a reboot
- Snapshots (Ctrl+F12): save a game or a program where it is, and go on later
- Cheats: endless lives and the like, from RetroArch's cheat files (none is included)
  or found in a running game with the menu's own search
- Screen captures (Shift+F12), saved on the card
- Updates itself from a release zip, keeping your files
- No shutdown needed: just switch it off
- A menu (F12): cartridge, disks and data packs, the reset switches, ADAM
  or ColecoVision, the hand controllers, video, sound and network
- Optional Ethernet or Wi-Fi with BMC64's web UI: manage the SD card from a
  browser, start and change disks, data packs and cartridges
- [FujiNet](https://fujinet.online/): FujiNet-PC on another computer
  connects over the network and its devices join the ADAM's (its CONFIG
  program, disks from its SD folder or TNFS servers, network devices)

## The ROMs

Coleco's ROMs are copyrighted and not included. Copy your own into the
card's `roms` folder: the ColecoVision's BIOS (`OS7.ROM`), and for the ADAM
its `EOS.ROM` and `WRITER.ROM` (SmartWriter), or MAME's `adam` set
unzipped, which BMAdam reads as it is. A ColecoVision needs only the
BIOS. Speech needs one more, `al2.bin`. See [docs/ROMS.txt](docs/ROMS.txt).

## The drives

The ADAM's disk drives and data drives are devices on AdamNet, its network
of peripherals. adamcore leaves them to a FujiNet or to its host; BMAdam
serves their blocks from image files on the card: `.dsk` disk images as ADAM emulators and
FujiNet keep them (their sectors 5:1 interleaved) and `.ddp` data packs,
256 blocks of 1K. What the ADAM writes goes straight to the file.

## Supported hardware

Every Pi the family runs on: the **Raspberry Pi 4 Model B and Pi 400**
(`kernel8-rpi4.img`, 64-bit), the **Raspberry Pi 5, Pi 500 and Pi 500+**
(`kernel_2712.img`, 64-bit), the **Raspberry Pi 3 Model B, B+ and A+ and
the Pi Zero 2 W** (`kernel8-32.img`), the **Pi 2 Model B** (`kernel7.img`)
and the **Pi Zero and Zero W** (`kernel.img`). The ADAM's Z80 at 3.58 MHz
is light work. It has been run on a Pi 5, at full speed; the Pi Zero,
Zero 2 W, 2, 3 and 4 haven't been tried yet. The menu shows the speed, as a percentage of the real
machine's. On the Pi 4 and 5 the display runs at the ADAM's 59.92 Hz, and
the CRT effect and smooth scaling are drawn by the 3D GPU. See
[docs/PI4.md](docs/PI4.md) and [docs/PI5.md](docs/PI5.md).

## Getting started

1. Format an SD card as FAT32.
2. Copy the contents of a release zip (or of `build/sdcard/` after building)
   to the root of the card.
3. Copy your ROMs to the card's `roms` folder (see above), and disks, data
   packs and cartridges to the `disks`, `datapacks` and `cartridges`
   folders.
4. Boot the Pi with a USB keyboard connected: the ADAM starts SmartWriter.
   Press **F12** for the menu: *Disks and Data Packs* puts a disk or data
   pack in and starts the ADAM from it, *Cartridge* starts a cartridge,
   *Machine* makes it a ColecoVision.

## Keys

| Key                  | On the ADAM                                       |
|----------------------|---------------------------------------------------|
| F12                  | BMAdam's menu                                     |
| Shift+F11            | The 80-column unit's screen or the ADAM's         |
| Shift+F12            | Save a screen capture on the card                 |
| Ctrl+F12             | Save a snapshot of the machine on the card        |
| F11                  | The keyboard is the ADAM's or hand controller 1   |
| F1 to F6             | The Smart Keys I to VI                            |
| F7, F8, F9, F10      | WILD CARD, UNDO, MOVE/COPY, STORE/GET             |
| Home                 | HOME                                              |
| Insert, Delete, End  | INSERT, DELETE, CLEAR                             |
| Page Down            | PRINT                                             |
| Esc                  | ESCAPE/WP                                         |
| Caps Lock            | LOCK                                              |
| The numeric keypad   | Hand controller 1's keypad (* and - are *, / and + are #) |

The keyboard is hand controller 1 on a ColecoVision and while an ADAM
runs a cartridge (F11 otherwise): the arrow keys move it, **Space** or
**Left Ctrl** is the left button, **Left Alt** or **Left Shift** the right
one, the digits are the keypad, **-** its * and **=** its #. As the ADAM's
keyboard, the digits press the keypad's too.

Gamepads are the hand controllers: the left stick or D-pad moves, **A** is
the left button and **B** the right, **X** and **Start** are 1 on the
keypad, **Y** 2, **L** * and **R** #. **Home**, or **Select+Start**
together, opens the menu, where the D-pad moves, **A** chooses and **B**
goes back.

See the [User Guide](docs/USER_GUIDE.md) for all the details, including the
options in `cmdline.txt` and the GPIO joystick wiring. All the documents are
listed in [docs/README.md](docs/README.md).

## Building

```
./build_sdcard.sh
```

builds everything (the kernels for all the boards; `./build_sdcard.sh pi4`
builds one) and stages the SD card files in `build/sdcard/`. It works on
Linux and macOS. See [docs/BUILDING.md](docs/BUILDING.md).

BMAdam can also run on a PC, in a simulator, for testing and debugging
(with gdb, lldb or strace), and live in a web page: see
[docs/SIMULATOR.md](docs/SIMULATOR.md).

## How it fits together

```
src/main.cpp, kernel.cpp   Circle kernel: USB, GPIO, SD card; runs the ADAM on core 1
src/fbl.cpp                Display (dispmanx layer, optional CRT shader), from BMC64
src/vchiqsound*.cpp        Sound over HDMI or the headphone jack, from BMC64
src/network.cpp, webui/    Ethernet / Wi-Fi and the web UI, from BMC64
src/host.h                 What the kernel offers the emulator
src/port/platform.c        The front end: the frame loop, settings, web UI requests
src/port/machine.c         The ADAM on adamcore: cartridges (MegaCart), the drives
src/port/supercart.c       Opcode's Super Game Cartridges, and what they save
src/port/keymap.c          The PC's keyboard as the ADAM's
src/port/input.c           Hand controllers: gamepads, GPIO joysticks, the keyboard
src/port/printer.c, paper.c  What the ADAM prints, as text files and pictures
src/port/modem.c           The modem's calls over the network
src/port/h19.c             The 80-column unit's terminal
src/port/snapshots.c       Snapshots
src/port/cheats.c          Cheats: the files, and the search for one
src/port/screen.c          The ADAM's picture to the display
src/port/audio.c           The sound output
src/port/roms.c            The ROMs on the card
src/port/menu.c, osd.c     The menu
src/port/usbsticks.c       USB sticks in the menu's file browser (with fswrap.c)
src/port/adamcore.mk       adamcore's source list
src/patches/               Changes to Circle and newlib
third_party/adamcore       adamcore (submodule)
third_party/pico9918-core  The F18A (submodule), for src/port/f18a.c
third_party/circle-stdlib  Circle and newlib (submodule)
src/av/, src/v3d/, src/kms Shared Pi 4/5 video, GPU and display drivers
src/desktop/               OpenAdam, for macOS, Windows and Linux (SDL 3)
tools/hostsim              Runs the emulator port on a PC for testing
```

## Licence

BMAdam is free software under the GNU General Public License version 3;
see [LICENSE](LICENSE). It includes software from other projects under
their own licences (adamcore under the GPL version 3 or later); see
[docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).
