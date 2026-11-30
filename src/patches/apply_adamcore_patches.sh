#!/bin/sh
#
# apply_adamcore_patches.sh - applies src/patches/adamcore_*.diff to
# adamcore (third_party/adamcore), each one only if it isn't there
# yet, so it can run before every build: the Pi kernels' Makefile and the
# PC simulator's both run it when they are read (make_all.sh, CI and
# tools/hostsim/run_tests.sh all build through them).
#
# A patch that is neither applied nor applies cleanly (adamcore updated
# under it) stops the build: see docs/UPDATING.md.
#
# This file is part of BMAdam, a bare metal Coleco ADAM emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#

HERE=$(cd "$(dirname "$0")" && pwd)
DIR=$HERE/../../third_party/adamcore

if [ ! -f "$DIR/src/adamnet.c" ]; then
    echo "apply_adamcore_patches.sh: no adamcore in third_party/adamcore" >&2
    exit 1
fi
cd "$DIR" || exit 1
for p in "$HERE"/adamcore_*.diff; do
    [ -f "$p" ] || continue
    if patch -p1 -R -s -f --dry-run < "$p" > /dev/null 2>&1; then
        continue
    fi
    if patch -p1 -s -f --dry-run < "$p" > /dev/null 2>&1; then
        patch -p1 -s -f < "$p" > /dev/null || exit 1
        echo "adamcore: applied $(basename "$p")" >&2
    else
        echo "apply_adamcore_patches.sh: $(basename "$p") doesn't apply to adamcore" >&2
        exit 1
    fi
done
exit 0
