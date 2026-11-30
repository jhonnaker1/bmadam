#!/bin/bash
#
# Runs BMAdam in the host simulator in real time, shown in a web page:
#
#   tools/hostsim/live.sh [ROMS_DIRECTORY] [PORT]
#
# then open http://127.0.0.1:PORT/ (default port 8064). The simulator's SD
# card is tools/hostsim/out/live, set up as the Pi's: the ROMs in its roms
# folder (those in ROMS_DIRECTORY, unzipped if they are MAME's adam.zip and
# coleco.zip). Copy disks, data packs and cartridges into its disks,
# datapacks and cartridges folders. Choosing Reboot (or Shut Down) in the
# menu starts it again. Ctrl+C stops it.
#
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROMS_DIR=${1:-}
PORT=${2:-8064}
CARD=$HERE/out/live

make -s -C "$HERE" -j4 || exit 1

mkdir -p "$CARD"/{roms,disks,datapacks,cartridges}
if [ -n "$ROMS_DIR" ]; then
    for f in "$ROMS_DIR"/*; do
        case "$f" in
            *adam.zip|*coleco.zip) unzip -qoj "$f" -x '*/*' -d "$CARD/roms" ;;
            *.zip) ;;
            *) cp "$f" "$CARD/roms/" 2>/dev/null ;;
        esac
    done
fi
cd "$CARD" || exit 1
while true; do
    BMADAM_LIVE=$PORT BMADAM_CMDLINE="root=$CARD ${BMADAM_CMDLINE:-}" \
        "$HERE/build/bmadam_sim" < /dev/null
    status=$?
    [ $status -ne 0 ] && exit $status
    echo "[live] restarting"
    sleep 1
done
