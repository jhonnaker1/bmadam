BMAdam - bare metal Coleco ADAM emulator for the Raspberry Pi
==============================================================

Copy everything here to the root of a FAT32 SD card and boot a Raspberry
Pi from it (Pi 5, 500, 4, 400, 3, Zero 2 W, 2, Zero), with a USB keyboard
(and a gamepad if you like) connected.

The ROMs: Coleco's are copyrighted, so they are not included. Copy yours
into the roms folder (see roms/README.txt): OS7.ROM (the ColecoVision's
BIOS), EOS.ROM and WRITER.ROM (the ADAM's), or MAME's adam set, unzipped.
A ColecoVision needs only OS7.ROM. Speech needs one more, al2.bin.

The ADAM starts SmartWriter. F12, Disks and Data Packs: a drive, Insert and
Start the ADAM from It, and choose a disk (.dsk, in disks) or a data pack
(.ddp, in datapacks). F12, Cartridge: a cartridge (.col, .rom, .bin, in
cartridges) starts. F12, Machine: Computer Reset (from the drives, or
SmartWriter), Game Reset (the cartridge), or a ColecoVision instead.

USB sticks (exFAT or FAT, up to three): while one is in, it is the folder USB: in
the card's top folder in the menu's file browser.

  F12        BMAdam's menu          F11        keyboard: ADAM's / controller
  Shift+F12  saves a screen capture on the card
  Ctrl+F12   saves a snapshot, to go on from later (F12, Snapshots)
  Shift+F11  the 80-column unit's screen, or the ADAM's
  F1-F6      Smart Keys I-VI        F7-F10     WILD CARD, UNDO, MOVE, STORE
  Home       HOME                   End        CLEAR
  Esc        ESCAPE/WP              Caps Lock  LOCK
  Numeric keypad: hand controller 1's keypad (* and - are *, / and + #)

Gamepads are the hand controllers: stick or D-pad to move, A the left
button, B the right, X and Start 1 on the keypad, Y 2, L *, R #, Home (or
Select+Start) for the menu.

Networking: choose Ethernet or Wi-Fi under Network in the menu (or add
network=ethernet or network=wifi to cmdline.txt), then open the address
shown on screen in a browser to manage the files on this card and start
disks, data packs and cartridges.

Updating: the web UI's Update page installs a new release's zip, or copy
the zip here as bmadam-update.zip and start BMAdam.

Made on this card when they are first used: printouts (what the ADAM prints),
snapshots, saves, screencaptures, harddisks, cheats, profiles, and phonebook.txt, the numbers the
ADAM's modem can call (F12, Network, Modem).

No need to shut down: just switch it off.

Licences: BMAdam is under the GPL version 3 (LICENSE.txt); the licenses
folder has the notices for other projects' code it includes (adamcore and
the rest), and the firmware folder the Raspberry Pi and Wi-Fi firmware's
licences.

Options are in cmdline.txt; see docs/USER_GUIDE.md in BMAdam's source for
all of them: https://github.com/jhonnaker1/bmadam
