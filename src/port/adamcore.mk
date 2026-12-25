#
# adamcore.mk - the adamcore sources BMAdam builds.
#
# adamcore (Thomas Cherryhomes's Coleco ADAM / ColecoVision emulator core)
# is the third_party/adamcore submodule, with BMAdam's patch
# (src/patches/adamcore_block_devices_patch.diff: the host's disk and data
# pack drives), which src/patches/apply_adamcore_patches.sh applies when
# this is read. The list is adamcore's own adamcore-sources.cmake, without
# its POSIX and Windows network code (net_posix.c, net_win32.c): in
# their place src/port/adamcore_net.c has it use the Pi's network.
#
# When updating adamcore, check adamcore-sources.cmake for added or removed
# files (see docs/UPDATING.md).
#

ADAMCORE_ROOT ?= .
ADAMCORE := $(ADAMCORE_ROOT)/third_party/adamcore

ADAMCORE_PATCHED := $(shell sh $(ADAMCORE_ROOT)/src/patches/apply_adamcore_patches.sh >&2 && echo yes)
ifneq ($(ADAMCORE_PATCHED),yes)
$(error adamcore's patches don't apply: see docs/UPDATING.md)
endif

ADAMCORE_SRCS = \
	adamnet.c \
	ay8910.c \
	boip.c \
	cart.c \
	debug.c \
	machine.c \
	palette.c \
	psg.c \
	sn76489.c \
	tms9928a.c \
	z80.c

# BMAdam's front end.
ADAMCORE_PORT_SRCS = \
	adamcore_net.c \
	audio.c \
	input.c \
	keymap.c \
	machine.c \
	roms.c \
	screen.c \
	screen_capture.c \
	statusbar.c

# adamcore's own warnings are left alone (-w).
ADAMCORE_CFLAGS = -std=gnu11 -w -I $(ADAMCORE)/include -I $(ADAMCORE)/src
