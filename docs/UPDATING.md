# Updating adamcore and Circle

## adamcore

adamcore is a git submodule in `third_party/adamcore`:
https://github.com/tschak909/adamcore (Thomas Cherryhomes's). BMAdam
changes it once, `src/patches/adamcore_block_devices_patch.diff`, which
`src/patches/apply_adamcore_patches.sh` applies whenever the kernel or the
PC simulator is built (so the submodule shows as modified); everything
else specific to BMAdam is in `src/port/`:

| File | What it has to do with adamcore |
|---|---|
| `src/port/adamcore.mk` | The list of adamcore's source files to compile (its `adamcore-sources.cmake`, without `net_posix.c` and `net_win32.c`) |
| `src/port/adamcore_net.c` | Its `src/net.h` functions, on the Pi's network (FujiNet-PC connects through them) |
| `src/port/machine.c` | Calls its API (`include/adamcore.h`): `adamcore_create()`, `adamcore_run_frame()`, the cartridge, block device and controller calls; reads its `palette_rgb` and VDP for the colours and the tests |
| `src/patches/adamcore_block_devices_patch.diff` | `adamcore_set_block_ops()`: AdamNet's devices 4 to 8 served by the host (`src/adamnet.c`) |

To move to a newer adamcore:

1. Point the submodule at the new commit (`git -C third_party/adamcore
   checkout .` first, to take the patch off).
2. Build the PC simulator (`make -C tools/hostsim`): the patch is applied
   then. If it doesn't apply, make the change again in the new
   `src/adamnet.c` and `include/adamcore.h` and write the patch anew
   (`git -C third_party/adamcore diff > src/patches/adamcore_block_devices_patch.diff`).
   If adamcore has drives of its own by then, the patch may not be needed.
3. Compare `adamcore-sources.cmake` with `ADAMCORE_SRCS` in
   `src/port/adamcore.mk`.
4. Build and test on the PC first: `tools/hostsim/run_tests.sh` (with
   `BMADAM_ROMS` and `BMADAM_MEDIA` set, see `docs/SIMULATOR.md`), and try
   some software in the live simulator (`tools/hostsim/live.sh`). Then
   build the kernels (`./build_sdcard.sh`) and try them on a Pi.
5. Update the commit in `docs/THIRD_PARTY.md` and commit:

   ```
   git add third_party/adamcore src/port src/patches docs/THIRD_PARTY.md
   git commit -m "Update adamcore to <commit>"
   ```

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
