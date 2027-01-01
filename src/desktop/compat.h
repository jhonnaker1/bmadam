/*
 * compat.h - what the Pi's port (src/port) takes from POSIX, on Windows.
 *
 * Built into every file on Windows (MinGW-w64), which has most of it
 * (dirent.h, unistd.h, strings.h) but not these.
 *
 * This file is part of BMAdam, a bare metal Coleco ADAM emulator for
 * the Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef OPENADAM_COMPAT_H_
#define OPENADAM_COMPAT_H_

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

/* Windows' mkdir() takes no mode. */
#define mkdir(path, mode) _mkdir(path)
/* The files are flushed (fflush) before: Windows has them then. _commit()
   on a descriptor that isn't open would stop the program. */
#define fsync(fd) ((void) (fd), 0)
/* Windows' rename() fails when there is a file with the new name already:
   this one puts it in its place, as everywhere else. (host_sdl.c) */
int compat_rename(const char *from, const char *to);
#define rename(from, to) compat_rename(from, to)
#endif

#endif /* OPENADAM_COMPAT_H_ */
