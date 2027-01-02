#
# adamcore.mk - the adamcore sources BMAdam builds.
#
# adamcore (Thomas Cherryhomes's Coleco ADAM / ColecoVision emulator core)
# is the third_party/adamcore submodule, built as it is. The list is
# adamcore's own adamcore-sources.cmake, without its POSIX and Windows
# network code (net_posix.c, net_win32.c): in their place
# src/port/adamcore_net.c has it use the Pi's network. Its optional media.c,
# blank.c and h19.c are left out too: they were made from BMAdam's machine.c,
# blank_media.c and h19.c, which BMAdam uses.
#
# When updating adamcore, check adamcore-sources.cmake for added or removed
# files (see docs/UPDATING.md).
#

ADAMCORE_ROOT ?= .
ADAMCORE := $(ADAMCORE_ROOT)/third_party/adamcore

ADAMCORE_SRCS = \
	adamlink.c \
	adamnet.c \
	ay8910.c \
	boip.c \
	cart.c \
	debug.c \
	eveclock.c \
	ide.c \
	machine.c \
	palette.c \
	psg.c \
	sn76489.c \
	sp0256.c \
	tms9928a.c \
	usart2651.c \
	z80.c

# BMAdam's front end.
ADAMCORE_PORT_SRCS = \
	adamcore_net.c \
	audio.c \
	blank_media.c \
	cheats.c \
	core_state.c \
	f18a.c \
	bbs_text.c \
	h19.c \
	input.c \
	keymap.c \
	machine.c \
	modem.c \
	paper.c printer.c \
	roms.c \
	screen.c \
	screen_capture.c \
	snapshots.c \
	statusbar.c \
	supercart.c

# adamcore's own warnings are left alone (-w).
ADAMCORE_CFLAGS = -std=gnu11 -w -I $(ADAMCORE)/include -I $(ADAMCORE)/src
