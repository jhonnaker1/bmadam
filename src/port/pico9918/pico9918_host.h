/*
 * pico9918_host.h - what pico9918-core asks of its host, BMAdam: the time, which
 * programs can read from the chip. It is the emulated machine's (f18a.c). The makefiles
 * include this before each of the library's files (pico9918.mk).
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef BMADAM_PICO9918_HOST_H_
#define BMADAM_PICO9918_HOST_H_

#include <stdint.h>
#include <time.h>

uint32_t f18a_time_us(void);
#define PICO9918_HOST_TIME_US() f18a_time_us()

/* The library's own clock, which nothing calls now, still has to compile. The Pi's C
   library doesn't declare these. */
#ifndef _POSIX_TIMERS
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 4
#endif
int clock_gettime(clockid_t clock, struct timespec *t);
#endif

#endif /* BMADAM_PICO9918_HOST_H_ */
