# Changelog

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
