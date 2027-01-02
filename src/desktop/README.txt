OpenAdam - a Coleco ADAM and ColecoVision emulator for macOS, Windows and Linux
===============================================================================

https://github.com/jhonnaker1/bmadam

OpenAdam is the desktop version of BMAdam, which does the same on a
Raspberry Pi. Both run adamcore, by Thomas Cherryhomes.

Coleco's ROMs can't come with OpenAdam. The first time it starts it asks
for them: choose MAME's adam.zip, or the files OS7.ROM, EOS.ROM and
WRITER.ROM one at a time. They are copied to the OpenAdam folder in your
Documents folder, which has:

  roms/         the ROMs (MAME's zips put here are unpacked)
  disks/        disk images (.dsk)
  datapacks/    data packs (.ddp)
  cartridges/   ColecoVision cartridges (.col, .rom, .bin)
  harddisks/    hard drives (.hdd)
  cheats/       RetroArch's cheat files (.cht)
  snapshots/    snapshots (Ctrl+F12)
  saves/        scores that games keep in their cartridge
  printouts/    what the ADAM prints
  openadam.cfg  settings
  openadam.log  the log of the last run

Your files can be anywhere else, too: the menu opens the computer's own
file dialog, and a file dropped on the window is put in and started.

F12, or a right-click, opens the menu. Alt+Enter (Cmd+Enter on a Mac) is
full screen. F1 to F6 are the ADAM's Smart Keys. F11 makes the keyboard
hand controller 1. Gamepads are found by themselves.

Settings can also be given when starting it, as name=value, for example
root=FOLDER to use another folder.

macOS: the app isn't signed by Apple. The first time, open it, then
allow it in System Settings, Privacy & Security ("Open Anyway").
Windows: SmartScreen may warn about an unknown app; choose More info,
Run anyway.
Linux: the .AppImage is one file: make it executable (chmod +x, or the
file's Properties) and run it. It needs glibc 2.35 or newer (Ubuntu
22.04, Debian 12, Fedora 36 and later).

OpenAdam is free software under the GNU General Public License version 3
or later (LICENSE). It includes adamcore (GPL 3 or later), pico9918-core
(MIT), SDL 3 (zlib), zlib and miniz (MIT).
