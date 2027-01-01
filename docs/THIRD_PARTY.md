# Third-Party Software

BMAdam incorporates software and other materials from third-party projects. Third-party components remain subject to their respective copyright and license terms.

The original copyright, license, and attribution notices supplied with these components are retained with their source where applicable. The notices and licences for code BMAdam adapts from other projects are in [`sdcard/licenses/`](../sdcard/licenses/), which becomes the `licenses` folder of the SD card.

## adamcore

BMAdam incorporates [adamcore](https://github.com/tschak909/adamcore), the Coleco ADAM and ColecoVision emulator core by Thomas Cherryhomes, under the GNU General Public License version 3 or later. adamcore's author describes it as a clean-room implementation, written from Coleco's ADAM Technical Reference Manual, chip data sheets and the author's own AdamNet references, without reference to other emulators' source code. The `third_party/adamcore` submodule is its GitHub repository at commit `268b34c` (2026-12-31). Its notice is in [`sdcard/licenses/adamcore.txt`](../sdcard/licenses/adamcore.txt).

BMAdam builds adamcore's sources without its POSIX and Windows network code ([`src/port/adamcore.mk`](../src/port/adamcore.mk)), and otherwise unchanged. BMAdam's changes to it are in adamcore itself since pull requests [9](https://github.com/tschak909/adamcore/pull/9), [12](https://github.com/tschak909/adamcore/pull/12), [13](https://github.com/tschak909/adamcore/pull/13), [14](https://github.com/tschak909/adamcore/pull/14), [15](https://github.com/tschak909/adamcore/pull/15), [16](https://github.com/tschak909/adamcore/pull/16), [17](https://github.com/tschak909/adamcore/pull/17), [18](https://github.com/tschak909/adamcore/pull/18), [19](https://github.com/tschak909/adamcore/pull/19), [20](https://github.com/tschak909/adamcore/pull/20), [24](https://github.com/tschak909/adamcore/pull/24), [25](https://github.com/tschak909/adamcore/pull/25), [26](https://github.com/tschak909/adamcore/pull/26), [27](https://github.com/tschak909/adamcore/pull/27), [29](https://github.com/tschak909/adamcore/pull/29) and [30](https://github.com/tschak909/adamcore/pull/30): AdamNet's disk and data pack drives, which adamcore forwards to a FujiNet, can be served by the host instead, the second data pack drive apart from the first; an empty keyboard answers with a NAK; the ADAM's I/O ports are decoded by their top three bits, as the hardware is (as MAME's ADAM driver models it; no MAME code is used); the Super Game Module's sound chip can be fitted to an ADAM; the Z80 waits one clock on each instruction fetch, as Coleco's manuals show; the palette can be changed while it runs; the host can turn the spinners on the controller ports; the ports' top bit rests at 0, as Coleco's schematic of the game board shows; the ADAM's printer can be served by the host; the Super Action Controller's third and fourth buttons can be pressed; the memory expander can be larger than 64K; Eve Electronics' clock and speech card, the ADAM Speech Synthesizer and the serial cards can be fitted; hard drives on Micro Innovations' IDE card and a parallel printer card's printer can be served by the host; the host can put a video chip of its own, the F18A, in the TMS9928A's place; the drives take only the lower half of a block's number, as Coleco's do; Coleco's ADAMLink modem can be fitted, with the host as its telephone line; the speech cards' volume can be set; and the ADAM's expansion ROM can be fitted. adamcore's optional drives from image files, new blank disks and 80-column terminal are from BMAdam too (pull requests [21](https://github.com/tschak909/adamcore/pull/21), [22](https://github.com/tschak909/adamcore/pull/22) and [23](https://github.com/tschak909/adamcore/pull/23)); BMAdam builds its own, not those. BMAdam's drives ([`src/port/machine.c`](../src/port/machine.c)) follow the ADAM Technical Reference Manual (the DCB layout and the block size) and the disk image layout [FujiNet](https://github.com/FujiNetWIFI/fujinet-firmware)'s ADAM disk code reads (GPL 3; no code is used); the MegaCart bank switching there follows its published description. What a new hard drive starts with ([`src/port/hard_drive_boot.h`](../src/port/hard_drive_boot.h)) is BMAdam's own code; how it is started, and the table before it, were found by disassembling AJM Software's hard disk system. The ADAM's keyboard codes ([`src/port/keymap.c`](../src/port/keymap.c)) are from the manual's keyboard table.

BMAdam's FujiNet link is adamcore's own (its `boip.c`), on the host's TCP connections ([`src/port/adamcore_net.c`](../src/port/adamcore_net.c)); listening for FujiNet-PC (`host_tcp_listen()` in [`src/network.cpp`](../src/network.cpp) and the simulator) is BMApple2's. [FujiNet-PC](https://github.com/FujiNetWIFI/fujinet-firmware) (GPL 3) is a separate program the user runs; none of its code is in BMAdam.

## pico9918-core

The F18A is [pico9918-core](https://github.com/visrealm/pico9918-core) 1.3.1 by Troy Schrapel, under the MIT licence, unmodified: the library of his PICO9918, which works as Matthew Hagerty's F18A does. The `third_party/pico9918-core` submodule is its repository at that release; its notice is in [`sdcard/licenses/pico9918-core.txt`](../sdcard/licenses/pico9918-core.txt). BMAdam builds it without its logos, diagnostics screens and debugger ([`src/port/pico9918.mk`](../src/port/pico9918.mk)), with its own version of the header the library's build makes ([`src/port/pico9918/`](../src/port/pico9918/)), and runs it from [`src/port/f18a.c`](../src/port/f18a.c).

## The ADAM's ROMs

Coleco's ROMs (the ColecoVision's OS 7, the ADAM's EOS and SmartWriter) are not included: the user supplies them (see [ROMS.txt](ROMS.txt)). BMAdam reads them under the names ADAM emulators use or the chips' names in [MAME](https://www.mamedev.org/)'s `adam` and `coleco` sets; no MAME code is used.

## The 80-column screen's font

The characters of the 80-column unit's screen ([`src/port/font_h19.h`](../src/port/font_h19.h)) are the `lat1-10` console font of the Linux [kbd](https://kbd-project.org) package by Andries Brouwer, Alexey Gladkov and Paul Gortmaker, under the GNU General Public License version 2 or later, as [Circle](https://github.com/rsta2/circle) includes it. The terminal itself ([`src/port/h19.c`](../src/port/h19.c)) is BMAdam's, written from the manuals it names, without other emulators' source code.

## zlib

BMAdam uses [zlib](https://zlib.net) 1.3.1 by Jean-loup Gailly and Mark Adler, unmodified, for the release zips its updater reads, under the zlib licence. The `third_party/zlib` submodule is [its repository](https://github.com/madler/zlib) at that release; its notice is in [`sdcard/licenses/zlib.txt`](../sdcard/licenses/zlib.txt).

## BMTRS80

BMAdam is based on [BMTRS80](https://github.com/jhonnaker1/bmtrs80), the bare metal TRS-80 emulator for the Raspberry Pi, under the GNU General Public License version 3: its repository, with its kernel, display, sound, network, web UI and test harness code.

## BMTI994A

BMTRS80 is based on [BMTI994A](https://github.com/jhonnaker1/bmti994a), the bare metal TI-99/4A emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI and test harness code is used here, and BMAdam's front end (`src/port/`: its frame loop, screen, sound, menu and on-screen display, with BMTI994A's menu font) is BMTI994A's, made for adamcore. The profiles, the updater, the screen captures and the web UI's disk drives are from BMTI994A 0.3.0; the updater is BMTRS80's, from BMA800XL and, through BMAmiga, from BMC64, by aminch.

## BMAtariST

BMTI994A, and so BMTRS80 and BMAdam, are based on [BMAtariST](https://github.com/jhonnaker1/bmatarist), the bare metal Atari ST emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMApple2

BMAtariST is based on [BMApple2](https://github.com/jhonnaker1/bmapple2), the bare metal Apple II emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMCoco

BMApple2 is based on [BMCoco](https://github.com/jhonnaker1/bmcoco), the bare metal Tandy Color Computer emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network, web UI, menu and test harness code is used here.

## BMA800XL

BMCoco is a fork of [BMA800XL](https://github.com/aminch/bma800xl), the bare metal Atari 800XL emulator for the Raspberry Pi, under the GNU General Public License version 3. Its kernel, display, sound, network and web UI code is used here, including its Raspberry Pi 4 and Pi 5 display, sound and GPU drivers, merged up to BMA800XL 1.4.7 (through BMAtariST). The screen captures' names, requests and web page, and the clock in the Network menu, are from BMA800XL 2.0; the web UI's drives follow its Media card. The profiles follow its own, which are from BMC64's by aminch.

## circle-stdlib

BMAdam uses the [circle-stdlib project](https://github.com/smuehlst/circle-stdlib), v21, which includes [Circle](https://github.com/rsta2/circle) by Rene Stange and the newlib C library.

See [`third_party/circle-stdlib/`](https://github.com/smuehlst/circle-stdlib/tree/v21) for the version used by BMAdam and its accompanying copyright and license information. newlib's notices are in [`sdcard/licenses/newlib.txt`](../sdcard/licenses/newlib.txt) and [`sdcard/licenses/libgloss.txt`](../sdcard/licenses/libgloss.txt).

The Raspberry Pi 4 and Pi 5 HDMI sound ([`src/av/hdmisound.cpp`](../src/av/hdmisound.cpp)) is adapted from Circle's HDMI sound driver, under Circle's GNU General Public License version 3 or later.

## GCC Runtime

BMAdam links runtime code from the [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) 15.2.rel1 (GCC), under the GNU General Public License version 3 with the GCC Runtime Library Exception 3.1. The toolchain's GCC licence section is in [`sdcard/licenses/GCC-Runtime.txt`](../sdcard/licenses/GCC-Runtime.txt).

## BMC64

BMAdam incorporates source code from the [BMC64 project](https://github.com/randyrossi/bmc64) by Randy Rossi and contributors.

See [BMC64](https://github.com/randyrossi/bmc64) for its source and its accompanying copyright and license information.

BMC64-derived files retain their original license and attribution notices: the Apache License 2.0 (see [the included license](../sdcard/licenses/Apache-2.0.txt)) or BMC64's GNU General Public License version 3. Modifications are identified in their headers.

## Raspberry Pi Firmware

BMAdam includes the Raspberry Pi boot firmware (`bootcode.bin`, `start.elf`, `fixup.dat`, and for the Raspberry Pi 4 `start4.elf` and `fixup4.dat`) and the Raspberry Pi 4 and Pi 5 device trees from the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware).

Their licences are next to them, in [`sdcard/firmware/`](../sdcard/firmware/) and on the SD card: `LICENCE.broadcom` for the firmware and `COPYING.linux` for the device trees. See the [Raspberry Pi firmware repository](https://github.com/raspberrypi/firmware/tree/master/boot) for more.

## crt-pi

BMAdam uses the crt-pi CRT shader by davej, as included in BMC64, under the GNU General Public License version 2 or later: on the ARM, and compiled for the Raspberry Pi 4 and Pi 5's 3D GPU from [`tools/v3dshader/crt.frag`](../tools/v3dshader/crt.frag). See [`sdcard/licenses/crt-pi.txt`](../sdcard/licenses/crt-pi.txt) and [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt).

## Mesa

BMAdam uses the [Mesa 3D graphics library](https://mesa3d.org/)'s Broadcom V3D drivers in three ways. The adapted files, with their copyright notices, and Mesa's MIT licence are in [`sdcard/licenses/Mesa-MIT.txt`](../sdcard/licenses/Mesa-MIT.txt).

- **Adapted into the Raspberry Pi 4 and Pi 5 kernels** ([`src/v3d/`](../src/v3d/)): control list packet layouts and packing rules, the rendering job, texture and tile layouts, and the GPU's device facts. The V3D 4.2 (Pi 4) material is from Mesa 26.2.4, the V3D 7.1 (Pi 5) material from Mesa 25.2.8.
- **Adapted into the shader compiler tool** ([`tools/v3dshader/`](../tools/v3dshader/)): the shader preparation that Mesa's drivers do before compiling. The tool is built on a PC against Mesa 25.2.8 and is not part of the SD card.
- **As the shader compiler:** the compiled shaders in `src/v3d/` (`shader_*.h`, `shader71_*.h`) are output of Mesa 25.2.8's V3D compiler. Compiling with Mesa doesn't make them Mesa code: the crt-pi shaders are under crt-pi's licence (above), the others are BMAdam's.

## Linux

For the 3D GPU of the Raspberry Pi 4 and Pi 5, BMAdam adapts parts of the Linux kernel's V3D driver and BCM2835 power domain driver ([`src/v3d/`](../src/v3d/)), from the [Raspberry Pi kernel](https://github.com/raspberrypi/linux/tree/rpi-6.18.y) (`rpi-6.18.y`), under the GNU General Public License version 2 or later. See [`sdcard/licenses/Linux-V3D.txt`](../sdcard/licenses/Linux-V3D.txt) and [`sdcard/licenses/GPL-2.0.txt`](../sdcard/licenses/GPL-2.0.txt).

The Raspberry Pi 4 and Pi 5 display implementation ([`src/kms/pi4/`](../src/kms/pi4/), [`src/kms/pi5/`](../src/kms/pi5/) and the HDMI sound in [`src/av/`](../src/av/)) was independently written using hardware information documented in the Linux vc4 driver (`rpi-6.18.y`). No code from that driver was copied or incorporated.

## Circle ARM stub

For the Raspberry Pi 4, BMAdam includes `armstub8-rpi4.bin`, built from [Circle's `boot/armstub`](https://github.com/rsta2/circle/tree/master/boot/armstub) source, under Circle's [GNU General Public License version 3](https://github.com/rsta2/circle/blob/master/COPYING).

## Wi-Fi Firmware

BMAdam includes the Wi-Fi firmware for the Raspberry Pi's wireless chip from the [RPi-Distro firmware-nonfree repository](https://github.com/RPi-Distro/firmware-nonfree), downloaded when BMAdam is built.

See the `firmware/` folder on the SD card for the Broadcom, Cypress and Synaptics licenses that accompany it.

The Pi 5's files (`brcmfmac43455-sdio.raspberrypi,5-model-b.*`) are copies of the `brcmfmac43455-sdio.*` files under the name Circle looks for on the Pi 5, under the same Cypress license.

## Other Third-Party Components

Additional third-party components and supporting materials may be present in the BMAdam source tree. Where such material is accompanied by its own copyright, license, or attribution notices, those notices and terms continue to apply.

## SDL 3 and miniz (OpenAdam only)

OpenAdam's packages have [SDL](https://github.com/libsdl-org/SDL) 3.4.22 by Sam Lantinga and others, under the zlib licence, and [miniz](https://github.com/richgel999/miniz) 3.1.2 by Rich Geldreich and others, under the MIT licence. They are downloaded when it is built, and neither is in BMAdam.
