# Updating adamcore and Circle

## adamcore

adamcore is a git submodule in `third_party/adamcore`:
https://github.com/tschak909/adamcore (Thomas Cherryhomes's). BMAdam uses
it unchanged: what it needed changed was contributed to adamcore (the pull
requests are listed in [THIRD_PARTY.md](THIRD_PARTY.md)). Everything specific to BMAdam is in `src/port/`:

| File | What it has to do with adamcore |
|---|---|
| `src/port/adamcore.mk` | The list of adamcore's source files to compile (its `adamcore-sources.cmake`, without `net_posix.c` and `net_win32.c`) |
| `src/port/adamcore_net.c` | Its `src/net.h` functions, on the Pi's network (FujiNet-PC connects through them) |
| `src/port/machine.c` | Calls its API (`include/adamcore.h`): `adamcore_create()`, `adamcore_run_frame()`, the cartridge, block device, hard drive and controller calls, and those for the printers, the clock and speech cards, the serial port of the 80-column unit and the modem; `adamcore_set_palette()` for the colours and `adamcore_get_machine_state()` (`include/adamcore_debug.h`) for the game mode; reads its VDP and clocks for the menu and the tests |
| `src/port/f18a.c` | The F18A in the place of its video chip (`adamcore_set_video_ops()`) |
| `src/port/modem.c` | The telephone line of its ADAMLink modem |
| `src/port/core_state.c` | Saves and loads the fields of its structs (`src/*.h`) for snapshots |

To move to a newer adamcore:

1. Point the submodule at the new commit (`git -C third_party/adamcore
   fetch`, then `checkout` the commit).
2. Build the PC simulator (`make -C tools/hostsim`).
3. Compare `adamcore-sources.cmake` with `ADAMCORE_SRCS` in
   `src/port/adamcore.mk`.
4. If its structs have changed (`git -C third_party/adamcore diff OLD NEW --
   src/*.h`), change `src/port/core_state.c` with them, and add one to `VERSION`
   in `src/port/snapshots.c`. Snapshots made before are then refused, unless
   `FIRST_VERSION` still allows them and the code can read them. The same goes for `f18a_state()` when pico9918-core is updated.
5. Build and test on the PC first: `tools/hostsim/run_tests.sh` (with
   `BMADAM_ROMS` and `BMADAM_MEDIA` set, see `docs/SIMULATOR.md`), and try
   some software in the live simulator (`tools/hostsim/live.sh`). Then
   build the kernels (`./build_sdcard.sh`) and try them on a Pi.
6. Update the commit in `docs/THIRD_PARTY.md` and commit:

   ```
   git add third_party/adamcore src/port docs/THIRD_PARTY.md
   git commit -m "Update adamcore to <commit>"
   ```

## pico9918-core

The F18A's library is a submodule in `third_party/pico9918-core`, used unchanged.
To move to a newer release: check it out, compare `src/CMakeLists.txt` with
`src/port/pico9918.mk` and `src/pico9918_build_config.h.in` with
`src/port/pico9918/pico9918_build_config.h` (the version is in there), see that
`src/port/f18a.c` still has every logo and diagnostics call the library makes,
run the tests, and update `docs/THIRD_PARTY.md`.

## circle-stdlib (Circle and newlib)

circle-stdlib is a submodule in `third_party/circle-stdlib`, pinned to the
same revision BMC64 uses. `make_all.sh` resets Circle and circle-newlib
(Circle's C library) and applies the patches in `src/patches/` to them
before building: `circle_*.diff` to Circle (multi-core and the USB FIQ,
`BUG_ON` off for VCHIQ on core 1, Logitech Bolt keyboards, the TCP receive
window for the web UI's uploads and the resend time for FujiNet, FatFs's
fast seek and exFAT, a cache for the card, the Pi 5's newer Ethernet chip,
and fixes to the timer, HDMI sound refills and USB) and `newlib_*.diff` to
circle-newlib (fast seek in big files, 64-bit file positions). Each is
described in `src/patches/README.md`.

To update, move the submodule to a new circle-stdlib release, run
`git submodule update --init --recursive`, then `./build_sdcard.sh`. If a
patch no longer applies, update it from the matching BMC64 patch or by
hand. `src/fbl.cpp` and `src/vchiqsoundbasedevice.cpp` use Circle's VC4
addon and may need the same changes BMC64 makes when it updates Circle.
