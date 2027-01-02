# Installation

## What you need

- A Raspberry Pi: a Pi 5, Pi 500 or Pi 500+, a Pi 4 Model B or Pi 400, a
  Pi 3 Model B, B+ or A+, a Pi Zero 2 W, a Pi 2 Model B, or a Pi Zero or
  Zero W. BMAdam has only been tried on a Pi 5, which runs it at full speed
- A microSD card (BMAdam itself needs only a few MB; disk images and data
  packs are tiny, and a hard drive's image takes 25 or 50 MB)
- An HDMI display, ideally one that accepts 720p at 60 Hz
- A USB keyboard; a USB gamepad if you like
- Your ADAM ROMs (see below)

## Prepare the SD card

1. Download `bmadam-v<version>.zip` from the releases page, or build it
   yourself (see [BUILDING.md](BUILDING.md)) and use `build/sdcard/`.
2. Format the SD card as FAT32.
3. Extract the zip to the root of the card, so that the kernels
   (`kernel_2712.img`, `kernel8-rpi4.img`, `kernel8-32.img`, `kernel7.img`,
   `kernel.img`) and `config.txt` are at the top level, not in a folder (a
   Pi 4 or 5 with them in a folder shows its firmware's "not found" screen).
4. Copy your ROMs into the `roms` folder (below), and your disk images,
   data packs and cartridges into `disks`, `datapacks` and `cartridges`.
5. Put the card in the Pi, connect the display and keyboard, and switch on.

There is no image to write and nothing to install on the card beyond
copying the files.

## The ROMs

Coleco's ROMs are copyrighted, so BMAdam can't include them. Copy yours
into the `roms` folder: `OS7.ROM` (the ColecoVision's BIOS), `EOS.ROM` and
`WRITER.ROM` (the ADAM's), or MAME's `adam` set, unzipped. A
ColecoVision needs only the BIOS. Speech needs one more, `al2.bin`. See
[ROMS.txt](ROMS.txt).

## First boot

The ADAM starts SmartWriter, its electronic typewriter: type. Press
**F12** for the menu: *Disks and Data Packs* puts a disk or data pack in a
drive and starts the ADAM from it, *Cartridge* starts a cartridge, and
*Machine* makes it a ColecoVision. What is in the drives and the slot is
kept for next time.

USB keyboards and gamepads can be plugged in and out while it runs.

The display is set to 720p at 60 Hz. If you get no picture, see
[Troubleshooting](USER_GUIDE.md#troubleshooting) in the User Guide.

## Networking (optional)

To manage the card's files from a browser (and copy the ROMs to it), and
start disks, data packs and cartridges from it,
turn on Ethernet or Wi-Fi under *Network* in the F12 menu, then reboot; the
web UI's address is shown at the bottom of the screen. For Wi-Fi, *Scan
for Wi-Fi Networks* lists the networks in range and asks for the password.
See [Networking and the web UI](USER_GUIDE.md#networking-and-the-web-ui).

## Upgrading

A BMAdam with the updater (0.2.0 or later) installs a release zip itself,
from the web UI's Update page or copied to the card as
`bmadam-update.zip`. It asks before it replaces anything, keeps the files
you changed and backs up the rest: see [UPDATER.md](UPDATER.md).

By hand, or from an older version: copy the new release's files over the
old ones, except for files you have changed: `config.txt` and
`cmdline.txt` if you edited them. Your settings (`bmadam.cfg`,
`wpa_supplicant.conf`, `phonebook.txt`), your profiles, snapshots, games' saves, cheats, printouts, ROMs,
disk images, data packs, hard drives and cartridges are not in the release zip and
stay as they are.

With networking on, a new kernel (`kernel_2712.img` for a Pi 5, 500 or
500+, `kernel8-rpi4.img` for a Pi 4 or 400, `kernel8-32.img` for a Pi 3 or
Zero 2 W, `kernel7.img` for a Pi 2, `kernel.img` for a Pi Zero or Zero W)
can also be uploaded in the web UI's file manager and started with
**Reboot**. Updates that change other files (the Pi firmware in the root or
in `firmware/`) need the card in a computer.
