#!/bin/bash
#
# Starts OpenAdam (src/desktop) with no display, no sound and no ROMs, takes
# a screenshot and quits it from a script (src/desktop/script.c), for CI:
#
#   tools/desktop_smoke.sh build-desktop/OpenAdam
#
set -u
APP=$1
DIR=$(mktemp -d)
ROOT=$DIR
command -v cygpath > /dev/null && ROOT=$(cygpath -m "$DIR")    # Windows
LOG=$DIR/openadam.log
printf 'wait 3\nshot %s\nkey F12\nwait 1\nquit\n' "$ROOT/shot.bmp" > "$DIR/script.txt"
OPENADAM_NO_ASK=1 SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy \
    "$APP" root="$ROOT" script="$ROOT/script.txt" enable_logging=file &
PID=$!
for i in $(seq 30); do
    kill -0 $PID 2> /dev/null || break
    sleep 1
done
if kill -0 $PID 2> /dev/null; then
    kill $PID
    cat "$LOG"
    echo "FAIL: it didn't quit"
    exit 1
fi
wait $PID
STATUS=$?
cat "$LOG"
[ $STATUS = 0 ] || { echo "FAIL: it stopped with $STATUS"; exit 1; }
for want in "the folder is" "profile Main" "isn't in the roms folder" "Shutting down"; do
    grep -q "$want" "$LOG" || { echo "FAIL: no \"$want\" in the log"; exit 1; }
done
[ -d "$DIR/roms" ] || { echo "FAIL: no roms folder made"; exit 1; }
[ "$(wc -c < "$DIR/shot.bmp")" -gt 100000 ] || { echo "FAIL: no screenshot"; exit 1; }
rm -rf "$DIR"
echo "PASS: the app starts"
