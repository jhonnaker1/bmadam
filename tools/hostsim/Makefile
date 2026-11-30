#
# Builds the PC test harness for the emulator port (see host_sim.c).
#
#   make -C tools/hostsim
#   tools/hostsim/run_tests.sh
#

ROOT := ../..
ADAMCORE_ROOT := $(ROOT)
include $(ROOT)/src/port/adamcore.mk

CC ?= cc
OUT := build

CFLAGS = -O2 -g -DBMADAM_HOST_LIBC
PORT_SRCS = platform.c menu.c osd.c fswrap.c usbsticks.c $(ADAMCORE_PORT_SRCS)
PORT_HEADERS = $(wildcard $(ROOT)/src/port/*.h) $(ROOT)/src/host.h

OBJS := $(addprefix $(OUT)/adamcore/,$(ADAMCORE_SRCS:.c=.o)) \
        $(addprefix $(OUT)/port/,$(PORT_SRCS:.c=.o)) \
        $(OUT)/host_sim.o $(OUT)/live.o

all: $(OUT)/bmadam_sim

$(OUT)/bmadam_sim: $(OBJS)
	$(CC) -o $@ $(OBJS) -lm -lpthread

$(OUT)/adamcore/%.o: $(ADAMCORE)/src/%.c $(wildcard $(ADAMCORE)/src/*.h) \
                     $(wildcard $(ADAMCORE)/include/*.h)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(ADAMCORE_CFLAGS) -c -o $@ $<

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(PORT_HEADERS) $(wildcard $(ADAMCORE)/include/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -std=gnu11 -I $(ROOT)/src/port -I $(ADAMCORE)/include -I $(ADAMCORE)/src \
	      -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -c -o $@ $<

$(OUT)/host_sim.o: host_sim.c live.h $(ROOT)/src/host.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/live.o: live.c live.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -DLIVE_HTML=\"$(abspath live.html)\" -c -o $@ $<

clean:
	rm -rf $(OUT)

.PHONY: all clean
