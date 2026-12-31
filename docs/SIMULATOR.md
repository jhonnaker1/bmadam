# Testing and debugging BMAdam on a PC

BMAdam isn't tested in QEMU. On the Pi it runs bare metal, on the Circle
kernel with no Linux underneath, and QEMU's Raspberry Pi machines don't
emulate enough of the Pi (its VideoCore display, HDMI sound, USB and Wi-Fi
as BMAdam uses them) to run it. There would be nothing to strace either:
strace follows a Linux program's system calls, and BMAdam makes none.

What BMAdam has instead is a **PC simulator** (`tools/hostsim`, from
BMCoco): the same emulator code that runs on the Pi (adamcore and
BMAdam's front end for it, `src/port/`), built as an ordinary program for
Linux or macOS, with a simulated display, sound, keyboard, joysticks and SD
card in place of the Pi's. Because it's an ordinary program, **gdb, lldb,
strace and the rest work on it** as on any other program.

## What it can and can't show

The simulator runs the ADAM's emulation, its ROMs, the menu, the disk and
data drives, cartridges, and BMAdam's pacing and sound logic. A
problem in any of those usually shows up in it too.

It does **not** run the Pi side: the Circle kernel, the Pi's display and
sound drivers, USB, Wi-Fi and Circle's network stack, and the SD card
driver. And a PC is much faster than a Pi: the simulator says nothing about
whether a Pi keeps up (the menu's speed line, on the Pi, does).

So the simulator is the first place to look, and if a problem doesn't show
up there, the Pi's log (at the end of this page) is the next.

## Setting it up

You need a C compiler, `make`, `git`, `curl`, `unzip` and Python 3. No
Raspberry Pi toolchain is needed for the simulator.

**Linux** (Debian, Ubuntu, Raspberry Pi OS):

```
sudo apt install build-essential git curl unzip python3 gdb strace
```

**macOS**: install Xcode's command line tools (`xcode-select --install`),
which include `clang`, `make`, `git` and the `lldb` debugger.

Get the source, with adamcore, pico9918-core and zlib (git submodules):

```
git clone https://github.com/jhonnaker1/bmadam
cd bmadam
git submodule update --init third_party/adamcore third_party/pico9918-core third_party/zlib
```

(`git clone --recursive` works too, but also fetches circle-stdlib, which
only the Pi build needs.)

Build and run the tests:

```
tools/hostsim/run_tests.sh
```

Coleco's ROMs can't be shipped, so without them the tests check only what
needs none: the message saying the ROMs are missing, the printer's page, the sound output, the
menu, settings, profiles, the web UI's requests, the updater's screen, the
Network menu's clock and Wi-Fi settings, USB sticks and the power key. The
script's `text` command prints the screen as text (the characters in the
VDP's name table, which is what SmartBASIC, CP/M and many games show), so
the tests can read it.

With the ROMs (MAME's `adam.zip` unzipped, or `OS7.ROM`, `EOS.ROM` and
`WRITER.ROM`), SmartWriter starts, is typed in and prints (as typewriter and
word processor), the mouse turns the spinners that a small test cartridge
reads with OS 7's own routine, screen captures are taken, and disks, data packs and cartridges are changed as the
web UI does. With a folder of
software too, each of these is tested if its file is there: `cpm.dsk`
(CP/M 2.2 for the ADAM: it starts from disk drive 1, saves a file, and the
disk image changes), `buck.ddp` (Buck Rogers' data pack, loaded from the
data drive), `dk.bin` (Donkey Kong's cartridge, on an ADAM and on a
ColecoVision, started from the keypad, with sound), `turbo.rom` (Turbo,
started with the mouse as its steering wheel) and `megacart.rom` (a
cartridge over 32K) and `tdos80.dsk` (TDOS installed for Orphanware's
80-column unit, with the SmartKeys on line 25) and `ajmhd.dsk` (AJM Software's
hard disk system 5.0: it divides a new hard drive, installs itself there and
starts from it), and with it `tdoside.dsk` (TDOS 4.59M: it installs itself on
that drive and saves a file there):

```
BMADAM_ROMS=~/adam/roms BMADAM_MEDIA=~/adam/software tools/hostsim/run_tests.sh
```

`snapshot_test.c` checks snapshots with the ROMs: a machine is saved and goes on,
another one takes its state and does the same, and both must end up the same to
the last bit, for programs that use each part of it. With `cpm.dsk`, snapshots
are also saved and restored with the keys and the menu.

`cheats_test.c` checks cheat files and the search for a cheat; the menu tests with
the ROMs use both on a small cartridge the tests make themselves.

Each test runs in its own folder under `tools/hostsim/out/`, which stands
in for the SD card, with its log (`log.txt`) and screenshots (`.ppm`).

With `cpm.dsk` there, the FujiNet link is tested too: `fake_fujinet.py`,
a stand-in FujiNet, connects as FujiNet-PC does and serves the disk as its
D1, which the ADAM starts from and saves a file on.

The modem is tested with a small disk of its own that dials as ADAMLink II does and
`fake_bbs.py`, a stand-in bulletin board that speaks telnet. With
`BMADAM_IP` set (see below) the modem calls real boards from the simulator too, over
the PC's network.

To try the real FujiNet-PC, build it for the ADAM from
[fujinet-firmware](https://github.com/FujiNetWIFI/fujinet-firmware)
(`./build.sh -p ADAM`, with CMake and MbedTLS 3; on a Mac
`CMAKE_PREFIX_PATH=$(brew --prefix mbedtls@3)`), add to its
`build/dist/fnconfig.ini`

```
[BOIP]
enabled=1
host=127.0.0.1
port=9997
```

and start it (`./fujinet -c fnconfig.ini -s SD` in `build/dist`), then the
simulator with `fujinet=1` in `BMADAM_CMDLINE` (live, or with a script):
the simulator listens on the PC's loopback address only.

## Using it live

```
tools/hostsim/live.sh
```

then open <http://127.0.0.1:8064/> in a browser. The ADAM's screen,
sound, keyboard and gamepads are in the page, and F12 opens BMAdam's menu
as on the Pi. The simulator's SD card is `tools/hostsim/out/live`, set up
as the Pi's. Give it a folder with your ROMs, which are copied to its
`roms` folder:

```
tools/hostsim/live.sh /path/to/your/adam/roms
```

Copy disks, data packs and cartridges into its `disks`, `datapacks` and
`cartridges` folders.

Options from `cmdline.txt` go in `BMADAM_CMDLINE`:

```
BMADAM_CMDLINE="volume=50" tools/hostsim/live.sh
```

Its messages (the same as the Pi's log) go to the
terminal. Ctrl+C stops it.

## Debugging it

### Where is it stuck? (gdb or lldb)

Start it live as above, get it into the state where it's stuck, and attach
a debugger to it from another terminal.

Linux:

```
sudo gdb -p $(pgrep -f build/bmadam_sim)
(gdb) thread apply all bt
```

macOS:

```
lldb -p $(pgrep -f build/bmadam_sim)
(lldb) thread backtrace all
```

The backtrace shows where each thread is, in BMAdam's and adamcore's
source (the simulator is built with debugging information). When the
emulation is running normally, the main thread is somewhere under
`bmadam_main()`, in `adamcore_run_frame()` or waiting for the next frame
in `host_video_present()`. Type `continue` to let it go on, or `detach` and `quit` to leave it
running.

To run it under the debugger from the start instead, run it from its SD
card folder:

```
cd tools/hostsim/out/live
BMADAM_LIVE=8064 BMADAM_CMDLINE="root=." gdb ../../build/bmadam_sim
(gdb) run < /dev/null
```

and press Ctrl+C in gdb when it's stuck.

### Scripts

The simulator can also run a script of key presses, typing and
screenshots on its standard input, with time measured in frames, so that a
problem can be repeated exactly. For example:

```
cd tools/hostsim/out/live
printf '300 shot screen.ppm\n310 key 0x45 1\n312 key 0x45 0\n340 shot menu.ppm\n341 quit\n' |
    BMADAM_CMDLINE="root=." ../../build/bmadam_sim
```

saves the screen at frame 300, presses F12 (USB HID usage 0x45) and
saves the menu at frame 340. The commands are listed at the top of
`tools/hostsim/host_sim.c`, and `tools/hostsim/run_tests.sh` has many
examples.

Useful settings, as environment variables:

| Variable                        | Does                                                       |
|---------------------------------|------------------------------------------------------------|
| `BMADAM_CMDLINE`             | Options as in `cmdline.txt` (`root=.` is the SD card)      |
| `BMADAM_REFRESH`             | The display's refresh rate (default 60)                    |
| `BMADAM_SIM_RATE`            | The sound output's rate (48000 for a Pi 4 or 5's HDMI)     |
| `BMADAM_IP`                  | Pretend the network is up with this address (from frame 100) |
| `BMADAM_WIFI`                | Pretend Wi-Fi is running, with a few networks to choose from |
| `BMADAM_REFRESH_LATER`       | Change the display's refresh rate to this at frame 30      |
| `BMADAM_USB`                 | USB sticks plugged in from the start (1 to 3): the folders `usb/`, `usb2/` and `usb3/`; the script's `usb` command plugs one in or pulls it out |
| `BMADAM_SOUND_MIN_MS`         | The board's shortest sound buffer, as the Pi 4 (32) and 5 (40) have |
| `BMADAM_SIM_TYPE_FRAMES`     | Frames each typed key is held (and then let go), 3 by default |

## On the Pi itself

On the Pi there is no debugger or strace, but there is a log. Add
`enable_logging=file` to the line in `cmdline.txt`, and BMAdam writes
`bmadam.log` in the root of the SD card (and to the serial port: GPIO14
TX and GPIO15 RX at 115200 baud, for a USB serial adapter, which keeps
working even when the SD card doesn't).

What the log shows:

- The Pi, the display and sound, the ROMs found, the machine, the
  cartridge and the media in the drives.
- If the emulation stops moving for 3 seconds, `Emulator has not moved for
  3 s; last seen:` and what it was doing. That line is the most useful one
  for a hang.

When something goes wrong, the most helpful report has:

1. What you did, step by step, and what happened.
2. The BMAdam version and which Pi.
3. `bmadam.log` from the card, with `enable_logging=file` (taking the
   card out right after the problem; the log is written as it goes).
4. Your `cmdline.txt` and `bmadam.cfg`, and the list of files in `roms`.
5. If it involves a disk, data pack or cartridge, which one, or the file
   if it's free to share.
