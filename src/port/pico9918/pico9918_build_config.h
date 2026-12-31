/*
 * pico9918_build_config.h - what pico9918-core's CMake build would write (from its
 * src/pico9918_build_config.h.in), for BMAdam's own build of it. When updating the
 * library, check that file for new settings, and set its version here.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef _PICO9918_BUILD_CONFIG_H
#define _PICO9918_BUILD_CONFIG_H

#define PICO9918_BUILD_PIXEL_SIZE 2
#define PICO9918_BUILD_TEXT80_8BPP 1
#define PICO9918_BUILD_RUNTIME_CHIP 1
#define PICO9918_BUILD_SINGLE_INSTANCE 0
#define PICO9918_BUILD_SW_VERSION 0x13          /* 1.3.1 */
#define PICO9918_BUILD_SW_PATCH 1
#define PICO9918_BUILD_SW_PRERELEASE 0
#define PICO9918_BUILD_PRERELEASE_STRING ""
#define PICO9918_BUILD_DEBUG_API 0
#define PICO9918_BUILD_LAYER_MASK 0
#define PICO9918_BUILD_STEP_CALLBACK 0

#endif /* _PICO9918_BUILD_CONFIG_H */
