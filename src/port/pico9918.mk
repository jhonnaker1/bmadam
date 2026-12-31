#
# pico9918.mk - the pico9918-core sources BMAdam builds.
#
# pico9918-core (Troy Schrapel's F18A and PICO9918 video chip library, MIT) is the
# third_party/pico9918-core submodule, built as it is, for src/port/f18a.c. Its own
# CMake build isn't used: src/port/pico9918/ has the header that makes and the host's
# clock. Left out are its overlays (the start-up logos and the diagnostics, whose
# calls f18a.c answers with nothing) and the debugger.
#

PICO9918 := $(ADAMCORE_ROOT)/third_party/pico9918-core/src

PICO9918_SRCS = \
	pico9918.c \
	pico9918_config.c \
	pico9918_frame.c \
	pico9918_palette.c \
	pico9918_util.c \
	gpu/gpu.c \
	gpu/tms9900.c

PICO9918_DEFINES = -DPICO9918_STATIC -DPICO9918_NO_SPLASH=1 -DPICO9918_TEXT80_8BPP=1 \
                   -DPICO9918_ASSET_PIXEL_SIZE=2 -include pico9918_host.h
PICO9918_INCLUDES = -I $(ADAMCORE_ROOT)/src/port/pico9918 -I $(PICO9918)
# Its own warnings are left alone (-w).
PICO9918_CFLAGS = -std=gnu11 -w $(PICO9918_DEFINES) $(PICO9918_INCLUDES) -I $(PICO9918)/gpu
