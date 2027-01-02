#
# Builds the PC test harness for the emulator port (see host_sim.c).
#
#   make -C tools/hostsim
#   tools/hostsim/run_tests.sh
#

ROOT := ../..
ADAMCORE_ROOT := $(ROOT)
include $(ROOT)/src/port/adamcore.mk
include $(ROOT)/src/port/pico9918.mk

CC ?= cc
OUT := build

CFLAGS = -O2 -g -DBMADAM_HOST_LIBC
PORT_SRCS = platform.c menu.c osd.c fswrap.c usbsticks.c profiles.c $(ADAMCORE_PORT_SRCS)
PORT_HEADERS = $(wildcard $(ROOT)/src/port/*.h) $(ROOT)/src/host.h

ZLIB := $(ROOT)/third_party/zlib
include $(ROOT)/src/port/zlib.mk

# The updater (src/update/), with the card's files in the test's folder.
UPDATE_SRCS := update_boot.c update_view.c update_host.c update_apply.c update_plan.c \
               update_manifest.c update_zip.c update_hash.c

PICO9918_OBJS := $(addprefix $(OUT)/pico9918/,$(PICO9918_SRCS:.c=.o))

OBJS := $(addprefix $(OUT)/adamcore/,$(ADAMCORE_SRCS:.c=.o)) $(PICO9918_OBJS) \
        $(addprefix $(OUT)/port/,$(PORT_SRCS:.c=.o)) \
        $(addprefix $(OUT)/zlib/,$(ZLIB_SRCS:.c=.o)) \
        $(addprefix $(OUT)/update/,$(UPDATE_SRCS:.c=.o) sd_fs_posix.o sd_fs_file.o) \
        $(OUT)/host_sim.o $(OUT)/live.o

all: $(OUT)/bmadam_sim $(OUT)/drives_test $(OUT)/keymap_test $(OUT)/printer_test \
     $(OUT)/h19_test $(OUT)/bbs_text_test $(OUT)/snapshot_test \
     $(OUT)/cheats_test $(OUT)/supercart_test

$(OUT)/keymap_test: keymap_test.c $(ROOT)/src/port/keymap.c $(PORT_HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -std=gnu11 -fsanitize=address,undefined -I $(ROOT)/src/port -Wall -o $@ $<

$(OUT)/bbs_text_test: bbs_text_test.c $(ROOT)/src/port/bbs_text.c $(ROOT)/src/port/bbs_text.h
	@mkdir -p $(OUT)
	$(CC) -g -O1 -fsanitize=address,undefined -Wall -o $@ $< $(ROOT)/src/port/bbs_text.c

$(OUT)/cheats_test: cheats_test.c $(ROOT)/src/port/cheats.c $(PORT_HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -std=gnu11 -fsanitize=address,undefined -I $(ROOT)/src/port -Wall -o $@ $<

$(OUT)/supercart_test: supercart_test.c $(ROOT)/src/port/supercart.c $(PORT_HEADERS) $(OUT)/zlib/crc32.o
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -std=gnu11 -fsanitize=address,undefined -I $(ROOT)/src/port -I $(ZLIB) -Wall \
	      -o $@ $< $(OUT)/zlib/crc32.o

$(OUT)/h19_test: h19_test.c $(ROOT)/src/port/h19.c $(PORT_HEADERS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -std=gnu11 -fsanitize=address,undefined -I $(ROOT)/src/port -Wall -o $@ $<

$(OUT)/printer_test: printer_test.c $(ROOT)/src/port/printer.c $(ROOT)/src/port/paper.c $(PORT_HEADERS) \
                     $(addprefix $(OUT)/zlib/,$(ZLIB_SRCS:.c=.o))
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -std=gnu11 -fsanitize=address,undefined -I $(ROOT)/src/port -I $(ZLIB) -Wall \
	      -o $@ $< $(ROOT)/src/port/paper.c $(addprefix $(OUT)/zlib/,$(ZLIB_SRCS:.c=.o))

$(OUT)/drives_test: drives_test.c $(ROOT)/src/port/machine.c $(ROOT)/src/port/h19.c $(PORT_HEADERS) \
                    $(OUT)/port/f18a.o $(PICO9918_OBJS) $(addprefix $(OUT)/adamcore/,$(ADAMCORE_SRCS:.c=.o)) $(OUT)/port/core_state.o $(OUT)/port/supercart.o $(OUT)/zlib/crc32.o
	$(CC) $(CFLAGS) -std=gnu11 -fsanitize=address,undefined -I $(ROOT)/src/port -I $(ZLIB) \
	      -I $(ADAMCORE)/include -I $(ADAMCORE)/src -Wall -Wno-unused-function -o $@ $< $(ROOT)/src/port/h19.c \
	      $(OUT)/port/f18a.o $(PICO9918_OBJS) \
	      $(addprefix $(OUT)/adamcore/,$(ADAMCORE_SRCS:.c=.o)) $(OUT)/port/core_state.o $(OUT)/port/supercart.o \
	      $(OUT)/zlib/crc32.o -lm

$(OUT)/snapshot_test: snapshot_test.c $(ROOT)/src/port/machine.c $(ROOT)/src/port/core_state.c \
                      $(ROOT)/src/port/h19.c $(PORT_HEADERS) $(OUT)/port/f18a.o $(PICO9918_OBJS) \
                      $(addprefix $(OUT)/adamcore/,$(ADAMCORE_SRCS:.c=.o)) $(OUT)/port/supercart.o $(OUT)/zlib/crc32.o
	$(CC) $(CFLAGS) -std=gnu11 -fsanitize=address,undefined -I $(ROOT)/src/port -I $(ZLIB) \
	      -I $(ADAMCORE)/include -I $(ADAMCORE)/src -Wall -Wno-unused-function -o $@ $< $(ROOT)/src/port/h19.c \
	      $(OUT)/port/f18a.o $(PICO9918_OBJS) \
	      $(addprefix $(OUT)/adamcore/,$(ADAMCORE_SRCS:.c=.o)) $(OUT)/port/supercart.o \
	      $(OUT)/zlib/crc32.o -lm

$(OUT)/bmadam_sim: $(OBJS)
	$(CC) -o $@ $(OBJS) -lm -lpthread

$(OUT)/adamcore/%.o: $(ADAMCORE)/src/%.c $(wildcard $(ADAMCORE)/src/*.h) \
                     $(wildcard $(ADAMCORE)/include/*.h)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(ADAMCORE_CFLAGS) -c -o $@ $<

PICO9918_HEADERS := $(wildcard $(PICO9918)/*.h $(PICO9918)/*/*.h $(ROOT)/src/port/pico9918/*.h)
$(OUT)/pico9918/%.o: $(PICO9918)/%.c $(PICO9918_HEADERS)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(PICO9918_CFLAGS) -c -o $@ $<

$(OUT)/port/machine.o $(OUT)/port/snapshots.o $(OUT)/port/supercart.o: CFLAGS += -I $(ZLIB)

$(OUT)/port/f18a.o: CFLAGS += $(PICO9918_DEFINES) $(PICO9918_INCLUDES)

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(PORT_HEADERS) $(wildcard $(ADAMCORE)/include/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -I $(ROOT)/src/port -I $(ADAMCORE)/include -I $(ADAMCORE)/src \
	      -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -c -o $@ $<

$(OUT)/zlib/%.o: $(ZLIB)/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(ZLIB_CFLAGS) -c -o $@ $<

UPDATE_HEADERS := $(wildcard $(ROOT)/src/update/*.h) $(ROOT)/src/sdcard/sd_fs.h \
                  $(ROOT)/src/host.h $(ROOT)/src/port/bmadam.h
$(OUT)/update/%.o: $(ROOT)/src/update/%.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -I $(ZLIB) -Wall -Wextra -c -o $@ $<

$(OUT)/update/sd_fs_posix.o: $(ROOT)/tools/sdcard/sd_fs_posix.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

$(OUT)/update/sd_fs_file.o: $(ROOT)/src/sdcard/sd_fs_file.c $(UPDATE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

$(OUT)/host_sim.o: host_sim.c live.h $(ROOT)/src/host.h $(ROOT)/src/port/screen_capture.h \
                     $(ROOT)/src/port/web_media.h $(ROOT)/src/port/profiles.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/live.o: live.c live.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -DLIVE_HTML=\"$(abspath live.html)\" -c -o $@ $<

clean:
	rm -rf $(OUT)

.PHONY: all clean
