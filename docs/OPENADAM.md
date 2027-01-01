# OpenAdam

OpenAdam is BMAdam for a desktop computer: macOS, Windows and Linux. It is the same
emulator (adamcore and `src/port`), in a window, with SDL 3 in place of the Pi's kernel.

[`src/desktop/README.txt`](../src/desktop/README.txt) comes with it: the ROMs, its folder,
the first start on each system. What the [user guide](USER_GUIDE.md) says of the machine, its
add-ons, disks, hard drives, cartridges, profiles, snapshots, cheats, printing and the
modem is true of OpenAdam too. This page is what differs.

## What differs from the Pi

- **Its folder** is `OpenAdam` in your Documents folder, in place of the SD card, and its
  settings are in `openadam.cfg` there, as `name=value` lines like `cmdline.txt`'s
- **The menu** (F12 or a right-click) opens the computer's own file dialog. A disk, data
  pack or cartridge dropped on the window is put in and started
- **Video** has *Full Screen* (Alt+Enter, or Cmd+Enter on a Mac) and *Smooth Scaling*
  in place of the Pi's display settings
- **Gamepads** have the layout that SDL knows for them. One that it doesn't know has the
  Pi's: buttons 1 to 4 are A, B, X and Y, then the shoulders, and 9 and 10 Select and Start
- **The mouse** as a spinner works after a click in the window; F12 frees it
- **FujiNet**: FujiNet-PC runs on the same computer and connects to 127.0.0.1, port 9997
- There is no web UI, updater, USB stick menu or GPIO joystick: the computer has its own

## Options of its own

On the command line, or in `openadam.cfg` (not `root` or `script`):

| Option | |
|---|---|
| `root=FOLDER` | Another folder in place of Documents/OpenAdam |
| `fullscreen=1` | Starts in full screen |
| `smooth=1` | Smooth scaling in place of sharp pixels |
| `vsync=off` | Doesn't wait for the display |
| `enable_logging=file` or `off` | The log, `openadam.log` (on, unless started from a terminal) |
| `script=FILE` | Keys, clicks and screenshots from a file, for tests: see `src/desktop/script.c` |

## Building

CMake, a C compiler and SDL 3:

```
cmake -S src/desktop -B build-desktop -DCMAKE_BUILD_TYPE=Release
cmake --build build-desktop -j8
```

`-DOPENADAM_VENDORED_SDL=ON` downloads SDL 3 and builds it into the program, as the
released packages have it. miniz is downloaded either way. The submodules needed are
`third_party/adamcore`, `third_party/pico9918-core` and `third_party/zlib`.

The Windows program can be built on a Mac or Linux with MinGW-w64:

```
cmake -S src/desktop -B build-win -DCMAKE_BUILD_TYPE=Release -DOPENADAM_VENDORED_SDL=ON \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/src/desktop/mingw-w64-x86_64.cmake
cmake --build build-win -j8
```

`.github/workflows/desktop.yml` builds and packages all three.
`tools/desktop_smoke.sh PROGRAM` checks that it starts, with no display or ROMs.
