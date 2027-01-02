# Build Instructions

BMAdam builds on Linux (Debian, Ubuntu, WSL) and macOS.

## Prerequisites

On Debian or Ubuntu:

```
sudo apt-get install build-essential git python3 curl xz-utils
```

On macOS (Apple silicon or Intel), with the Xcode command line tools and
[Homebrew](https://brew.sh):

```
xcode-select --install
brew install bash gnu-getopt
```

circle-stdlib's `configure` needs bash 4 or later and GNU `getopt`, which
`make_all.sh` puts first on the PATH on macOS. newlib's build would like
`makeinfo` (texinfo) for its manuals and Circle's Wi-Fi firmware download
uses `wget`; without them, `make_all.sh` and `make_wifi_firmware.sh` use
stand-ins (the manuals aren't needed, and `curl` does the download).

The Arm GNU Toolchain 15.2.rel1 is downloaded into
`~/.cache/bmadam/toolchains` the first time a build needs it
(`get_gnu_toolchain.sh`), built for your computer (Linux or macOS):
`arm-none-eabi` for the 32-bit Pi Zero, 2 and 3 kernels, `aarch64-none-elf`
for the 64-bit Pi 4 and 5 kernels. If it can't be downloaded,
`BMADAM_ALLOW_ANY_TOOLCHAIN=1` lets the build use whatever
`arm-none-eabi-gcc` (or `aarch64-none-elf-gcc`) is on the PATH.

## Downloading the files

```
git clone --recursive https://github.com/jhonnaker1/bmadam.git
```

or, in an existing clone, `git submodule update --init --recursive`.

## Building an SD card

```
./build_sdcard.sh
```

builds everything from clean and stages the boot partition in
`build/sdcard`, with a kernel for each board: `kernel8-32.img` for the Pi 3
and Pi Zero 2 W, `kernel7.img` for the Pi 2, `kernel.img` for the Pi Zero
and Zero W, `kernel8-rpi4.img` (with `armstub8-rpi4.bin`) for the Pi 4 B
and Pi 400, and `kernel_2712.img` for the Pi 5, Pi 500 and Pi 500+.
`./build_sdcard.sh pi3`, `./build_sdcard.sh pi2`, `./build_sdcard.sh pi0`,
`./build_sdcard.sh pi4` or `./build_sdcard.sh pi5` builds just one, and
`./build_sdcard.sh pi4 pi5` several. Copy the contents of that folder to the root of a FAT32
formatted SD card.

The PC tests (`tools/hostsim`, `tools/pi4kms`, `tools/pi4scaler`,
`tools/cardcache` and `tools/update`, below)
run first, and the build stops if any of them fails; `--skip-tests` leaves
them out.

While developing, `./build_sdcard.sh --skip-patches` keeps the third party
libraries already built and only rebuilds the kernel, which takes seconds.
The libraries are built for one board at a time, so without a board it
rebuilds the kernel for the board built last; a board they aren't built for
is built from clean. With
[networking](USER_GUIDE.md#networking-and-the-web-ui) on, a new kernel can
then be uploaded to the Pi from the web UI and the Pi
rebooted from there, without touching the SD card.

## The individual steps

1. `./clean_all.sh` cleans everything, including the third party builds,
   and resets Circle to its pinned revision.
2. `./make_all.sh [pi0|pi2|pi3|pi4|pi5] [--skip-patches]` applies `src/patches/` to
   Circle, builds circle-stdlib (Circle and newlib) and the Circle addons
   for one board (pi3 if none is given), then the kernel: `kernel8-32.img`
   for pi3, `kernel7.img` for pi2, `kernel.img` for pi0 (Circle's Raspberry
   Pi 1), `kernel8-rpi4.img` (64-bit) for pi4,
   which also builds Circle's `armstub8-rpi4.bin`, `kernel_2712.img`
   (64-bit) for pi5. It only needs running again after
   `clean_all.sh` or a change to the patches or circle-stdlib. To change
   board, run `clean_all.sh` first (make_all.sh refuses otherwise).
3. `source get_gnu_toolchain.sh && make` rebuilds just the kernel (for the
   Pi 4 and 5: `BMADAM_AARCH=64 source get_gnu_toolchain.sh && make`).
4. `./make_wifi_firmware.sh DIR` puts the Wi-Fi firmware in `DIR/firmware`
   (`build_sdcard.sh` does this).

The Pi 3 kernel also runs on the Pi Zero 2 W. `config.txt` has a section
per board that picks its kernel. The Pi Zero has one core, so its kernel
runs the emulator on core 0 and looks after USB between frames, where the
other boards use core 1 for the emulator. See [PI4.md](PI4.md) and [PI5.md](PI5.md)
for how the Pi 4 and 5 builds differ.

## Testing on a PC

`tools/hostsim` builds the emulator port (adamcore plus `src/port/`) for
the PC, with a simulated display, sound and input in place of the Raspberry
Pi. Coleco's ROMs can't be shipped, so without them it tests what needs
none: the message saying they're missing, the sound at 44.1 and 48 kHz,
the menu, saved settings, web UI requests, USB sticks and the power key.
With `BMADAM_ROMS` set to a folder with the ROMs, SmartWriter is typed in
too, and with `BMADAM_MEDIA` set to a folder of software, CP/M starts from
a disk and saves a file on it, a data pack loads, and cartridges start
and are played (see [SIMULATOR.md](SIMULATOR.md)).

```
tools/hostsim/run_tests.sh
```

Screenshots (`.ppm`) are written to `tools/hostsim/out/`.

To play with the port on the PC, run it live:

```
tools/hostsim/live.sh
```

and open http://127.0.0.1:8064/ in a browser: the screen, keyboard,
sound and gamepads (through the browser's Gamepad API) are in the page. The
simulator's SD card is `tools/hostsim/out/live`, set up as the Pi's. This
runs BMAdam's port and adamcore on the PC, not the Pi kernel (no emulator
shows the Pi's VideoCore display). The web page is served on 127.0.0.1
only.

The simulator can also be driven by a script of key presses, typing
and screenshots; see the top of `tools/hostsim/host_sim.c` for the
commands. [SIMULATOR.md](SIMULATOR.md) has more: setting it up, debugging
it with gdb, lldb or strace, and getting a log from the Pi.

`tools/pi4scaler` tests the shared Pi 4/5 ARM smooth scaling and CRT shader
(`src/av/scaler.*`): every pixel is checked against crt-pi worked out in
floating point, and the pictures are written to `tools/pi4scaler/out/`.
It also tests where the picture goes on the display (`src/av/layout.h`,
every Pi).
`tools/pi4kms` tests the Pi 4/5 direct display drivers (`src/kms/`, see
[PI4.md](PI4.md) and [PI5.md](PI5.md)): shared filter kernels, EDID, mode
choice, HDMI packets and audio clocks, each board's display lists and
PHY settings, and how frames are paced and buffered.
Both come from BMA800XL. `tools/cardcache` tests the cache for the SD card
and USB sticks (`src/patches/circle_fatfs_sectorcache_patch.diff`) on disks
in memory.

```
tools/pi4scaler/run_tests.sh
tools/pi4kms/run_tests.sh
tools/cardcache/run_tests.sh
```

`tools/update/test/run_tests.py` builds the BMAdam Updater (`src/update/`)
with the PC's C compiler (`cc`, or `HOST_CC`, with AddressSanitizer) and runs
it on test cards: updates, downgrades, repairs, bad packages and a power cut
at every step. With Node.js on the PATH it also tests the web UI's Update
page. `--cache DIR` adds a test with two real releases (see the script).

```
python3 tools/update/test/run_tests.py
```

## OpenAdam, the desktop version

`src/desktop` is BMAdam for macOS, Windows and Linux, with CMake and SDL 3: see
[OPENADAM.md](OPENADAM.md).

## The web UI

The web UI's pages are in `src/webui/assets/`. They are compiled into the
kernel through `src/webui/webui_assets.c`, which the Makefile regenerates
with `tools/gen_webui_assets.py` whenever an asset changes.

## The BMAdam Updater

The updater ([UPDATER.md](UPDATER.md)) is configured by `updater.cfg` in the
top folder:

| `updater` | What is built |
| --- | --- |
| `on` | The updater and the web UI's Update page. |
| `kernel_only` | The updater only, with no Update page: an update is a release zip copied to the card as `bmadam-update.zip`. |
| `off` | No updater: `src/update/` is left out, `bmadam-update.zip` is ignored, there is no Update page, the SD card gets no `bmadam-manifest.txt`, and the updater's tests and release check are skipped. No `updater.cfg` is the same. |

`repo` is the GitHub repository whose releases are official. The Update page
lists and trusts its releases, and `make_all.sh` runs
`tools/update/gen_update_manifest.py sync`, which adds newly published
releases to `release/manifest_history.txt` and `release/release_digests.txt`;
commit those. Leave `repo` empty to never contact GitHub. A fork with its own
releases sets `repo` to its repository, empties `release/release_digests.txt`
and runs `gen_update_manifest.py seed`.

`build_sdcard.sh` writes `bmadam-manifest.txt` (this version's files and
every earlier release's) into `build/sdcard`, so release zips carry it. See
[tools/update/GEN_UPDATE_MANIFEST.md](../tools/update/GEN_UPDATE_MANIFEST.md).

To try an update before a release:

```
./build_test_update.sh [version]
```

turns `build/sdcard` into `build/bmadam-update.zip`, labelled one version
above `VERSION` (the same version is a repair, a lower one a downgrade). Put
it in the top folder of a card running a build with the updater, by hand or
with the web UI's Update page (which warns that it isn't an official
release), and boot.

## Layout

| Path                         | What                                        |
|------------------------------|---------------------------------------------|
| `src/main.cpp`, `kernel.*`   | Circle kernel; USB, GPIO, SD card, cores    |
| `src/network.*`              | Ethernet / Wi-Fi start up (from BMC64)      |
| `src/network_time_sync.*`    | Clock from the network (from BMC64)         |
| `src/webui/`                 | Web UI server, file manager and pages (from BMC64) |
| `src/sdcard/`                | SD card helpers used by the web UI (from BMC64) |
| `src/fbl.*`, `crt_pi_*`      | Display layer and CRT shaders (from BMC64)  |
| `src/vchiqsound*`            | Sound through the VideoCore (from BMC64)    |
| `src/options.*`              | `cmdline.txt` options                       |
| `src/host.h`                 | Interface between kernel and emulator       |
| `src/port/platform.c`        | The front end: the frame loop, settings, web UI requests |
| `src/port/machine.c`, `adam_machine.h` | The ADAM on adamcore: the ROMs, cartridges (MegaCart), the disk and data drives, the controllers |
| `src/port/screen.c`          | The ADAM's picture to the display           |
| `src/port/f18a.c`, `pico9918.mk`, `pico9918/` | The F18A: pico9918-core on adamcore's video chip hook, and how it is built |
| `src/port/audio.c`           | adamcore's sound to the output, kept about half full |
| `src/port/keymap.c`          | The PC's keyboard as the ADAM's             |
| `src/port/input.c`           | Keyboard, gamepads, GPIO joysticks and the mouse as the hand controllers and spinners |
| `src/port/printer.c`         | The ADAM's printer and the parallel printer card's: what they are sent, as text files on the card |
| `src/port/paper.c`           | The page in the printer card's printer, dot by dot: printed pictures as PNG files |
| `src/port/modem.c`, `bbs_text.c` | The far end of the ADAMLink modem: the phone book, calls and telnet; boards' ANSI screens as plain text or for the 80-column unit |
| `src/port/h19.c`, `font_h19.h` | The 80-column unit's terminal (Heath H19, and ANSI codes) and its font |
| `src/port/blank_media.c`, `hard_drive_boot.h` | New blank disks, data packs and hard drives |
| `src/port/roms.c`            | The ROMs on the card                        |
| `src/port/menu.c`, `osd.c`, `font_adam.h` | The menu, its on-screen display and font (`tools/make_font.py`) |
| `src/port/profiles.c`        | Profiles: more than one machine on the card |
| `src/port/screen_capture.c`  | Screen captures                             |
| `src/port/snapshots.c`, `core_state.c`, `snapshot_io.h` | Snapshots: the file and going back to one; adamcore's state in it; how the parts are written |
| `src/port/supercart.c`       | Opcode's Super Game Cartridge: its banks, its flash chip and the file of what a game saves |
| `src/port/cheats.c`          | Cheats: RetroArch's files, and the search for one |
| `src/port/web_media.h`       | The web UI's drives and cartridge slot (in `platform.c`) |
| `src/update/`                | The BMAdam Updater (from BMC64, through BMA800XL, BMAmiga, BMTRS80 and BMTI994A) |
| `src/port/fswrap.c`          | File calls on the Pi (`--wrap`): `stat()` of the card's root, which FatFs can't do, and the USB sticks' folders |
| `src/port/usbsticks.c`       | USB sticks in the menu's file browser; pulling one out takes its disks out |
| `src/port/posix_extra.c`     | `access()`, `chmod()`, `umask()` for newlib |
| `src/port/adamcore.mk`, `adamcore_net.c` | Which adamcore sources are built, and how; its network calls |
| `src/patches/`               | Changes applied to Circle and circle-newlib by `make_all.sh` |
| `src/pi45/`                  | Pi 5 fan control and power button           |
| `sdcard/`                    | Files for the SD card                       |
| `third_party/adamcore`       | adamcore (submodule)                        |
| `third_party/pico9918-core`  | The F18A's library (submodule)              |
| `third_party/zlib`           | zlib (submodule), for the updater           |
| `third_party/circle-stdlib`  | Circle and newlib (submodule)               |
| `src/av/`                    | Shared Pi 4/5 video, ARM scaling / CRT shader and sound |
| `src/v3d/`                   | Shared Pi 4/5 GPU driver and CRT rendering  |
| `src/kms/common/`            | Shared Pi 4/5 filter kernels and mode calculations |
| `src/kms/pi4/`               | Pi 4 direct display driver and PHY          |
| `src/kms/pi5/`               | Pi 5 direct display driver and PHY          |
| `tools/hostsim`              | PC test harness; `drives_test.c` tests the disk images and data packs, `printer_test.c` the printer's page, `cheats_test.c` cheat files and the search, `supercart_test.c` Opcode's cartridge board (and `make_supercart.py` makes a cartridge on it), `h19_test.c` the 80-column terminal, `bbs_text_test.c` boards' screens, `keymap_test.c` the keyboard, `snapshot_test.c` snapshots |
| `tools/cardcache`            | PC test of the SD card and USB stick cache  |
| `tools/update`               | The updater's release tools and PC tests    |
| `release/`                   | The updater's history of every release's files |
| `tools/pi4scaler`            | PC test of shared Pi 4/5 ARM scaling and CRT rendering |
| `tools/pi4kms`               | PC test of Pi 4/5 display driver calculations |
