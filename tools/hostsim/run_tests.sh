#!/bin/bash
#
# Runs the emulator port on the PC (see host_sim.c) through a set of
# scripted tests and checks the results.
#
#   tools/hostsim/run_tests.sh
#   BMADAM_ROMS=~/roms BMADAM_MEDIA=~/adam tools/hostsim/run_tests.sh
#
# Coleco's ROMs can't be shipped, so without them only what needs none is
# tested: the message saying they are missing, the menu, settings, the web
# UI's requests, USB sticks and the sound buffer. BMADAM_ROMS is a folder
# with them (MAME's adam.zip unzipped: os7.u2, "eos 6 rev 57 08dd.u22",
# wp_r80.rom; or OS7.ROM, EOS.ROM, WRITER.ROM): SmartWriter is typed
# in. BMADAM_MEDIA is a folder with software to run, each test done if its
# file is there: cpm.dsk (CP/M 2.2 for the ADAM, which saves a file, from
# BMAdam's disk drive and from a stand-in FujiNet, fake_fujinet.py),
# buck.ddp (Buck Rogers' data pack), dk.bin (Donkey Kong's cartridge) and
# megacart.rom (a cartridge over 32K that needs the Super Game Module,
# as Adventure Island does). Output, including screenshots
# (.ppm), goes to tools/hostsim/out/.
#

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
OUT=$HERE/out
SIM=$HERE/build/bmadam_sim

make -s -C "$HERE" -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)" || exit 1

rm -rf "$OUT"
mkdir -p "$OUT"

FAILED=0
pass() { echo "PASS  $1"; }
fail() { echo "FAIL  $1: $2"; FAILED=$((FAILED + 1)); }

# run NAME REFRESH CMDLINE SCRIPT [ROMS]: runs the simulator in out/NAME, a
# stand-in SD card with the ROM files of the folder ROMS (none by default)
# in its roms folder.
run() {
    local name=$1 refresh=$2 cmdline=$3 script=$4 roms=${5-}
    mkdir -p "$OUT/$name/roms"
    if [ -n "$roms" ] && [ ! -f "$OUT/$name/roms/.copied" ]; then
        cp "$roms"/* "$OUT/$name/roms/" 2>/dev/null
        touch "$OUT/$name/roms/.copied"
    fi
    (cd "$OUT/$name" && printf "$script" | BMADAM_REFRESH=$refresh \
        BMADAM_CMDLINE="root=. $cmdline" "$SIM" > log.txt 2>&1)
}

# check_log NAME REGEX MESSAGE: the log must contain REGEX
check_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see out/$1/log.txt)"
    fi
}

# check_cfg NAME FILE REGEX MESSAGE: out/NAME/FILE must have a line REGEX
check_cfg() {
    if grep -Eq "$3" "$OUT/$1/$2" 2>/dev/null; then
        pass "$1: $4"
    else
        fail "$1" "$4 (not in out/$1/$2)"
    fi
}

# check_text NAME REGEX MESSAGE: the screen's text (the script's "text"
# command, in the log) must have a line REGEX
check_text() {
    if sed -n '/screen:$/,/end of screen/p' "$OUT/$1/log.txt" | grep -Eq "$2"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see the screen in out/$1/log.txt)"
    fi
}

no_underruns() {
    if grep -q "underruns [1-9]" "$OUT/$1/log.txt"; then
        fail "$1" "audio underrun (see out/$1/log.txt)"
    else
        pass "$1: no audio underruns"
    fi
}

# sound_made NAME: something other than silence reached the output
sound_made() {
    local changes
    changes=$(grep "changing samples" "$OUT/$1/log.txt" | tail -1 | sed 's/.*changing samples \([0-9]*\).*/\1/')
    if [ "${changes:-0}" -gt 0 ]; then
        pass "$1: sound output"
    else
        fail "$1" "no sound reached the output"
    fi
}

# count NAME FILE R G B: how many pixels of that colour (as the RGB565
# frame buffer has it) the screenshot has
count() {
    python3 - "$OUT/$1/$2.ppm" "$3" "$4" "$5" <<'EOF'
import sys
try:
    data = open(sys.argv[1], 'rb').read()
except OSError:
    print(0)
    sys.exit(0)
parts = data.split(b'\n', 3)
px = parts[3]
r, g, b = (int(v) for v in sys.argv[2:5])
want = bytes([(r >> 3) * 255 // 31, (g >> 2) * 255 // 63, (b >> 3) * 255 // 31])
print(sum(1 for i in range(0, len(px), 3) if px[i:i + 3] == want))
EOF
}

# The menu's cyan (osd.c's C_BG, 0x475e).
CYAN="64 232 240"

# colour NAME FILE R G B MIN WHAT: at least MIN pixels of that colour
colour() {
    local n
    n=$(count "$1" "$2" $3 $4 $5)
    if [ "$n" -ge "$6" ]; then
        pass "$1: $7 ($2)"
    else
        fail "$1" "$7: only $n pixels in $2.ppm"
    fi
}

same() {
    if [ -f "$OUT/$1/$2.ppm" ] && [ -f "$OUT/$1/$3.ppm" ] && cmp -s "$OUT/$1/$2.ppm" "$OUT/$1/$3.ppm"; then
        pass "$1: $2 and $3 are the same"
    else
        fail "$1" "$2 and $3 differ"
    fi
}
differ() {
    if [ -f "$OUT/$1/$2.ppm" ] && [ -f "$OUT/$1/$3.ppm" ] && ! cmp -s "$OUT/$1/$2.ppm" "$OUT/$1/$3.ppm"; then
        pass "$1: $2 and $3 differ"
    else
        fail "$1" "$2 and $3 should differ"
    fi
}

# USB HID usages used below.
F11=0x44 F12=0x45 DOWN=0x51 UP=0x52 ENTER=0x28 ESC=0x29 POWER=0x66 KP1=0x59 ROW1=0x1e

# KEY USAGE FRAME: press at FRAME, release two frames later
key() { printf '%d key %s 1\\n%d key %s 0\\n' "$2" "$1" $(($2 + 2)) "$1"; }
# HOLD USAGE FROM TO: held from FROM to TO
hold() { printf '%d key %s 1\\n%d key %s 0\\n' "$2" "$1" "$3" "$1"; }
# DOWNS N FRAME: N presses of Down from FRAME, four frames apart
downs() {
    local i
    for ((i = 0; i < $1; i++)); do key $DOWN $(($2 + i * 4)); done
}

echo "No ROMs"
run noroms 60 "" "100 shot a.ppm\n110 audio\n111 quit\n"
check_log noroms "BIOS \\(OS7\\.ROM\\) isn't in the roms folder" "it says the ROMs are missing"
colour noroms a $CYAN 5000 "on the menu's screen"
check_log noroms "view 640x460" "shown in the on-screen display"
run norom-cv 60 "colecovision=1" "100 quit\n"
check_log norom-cv "BIOS \\(OS7\\.ROM\\) isn't in the roms folder" "a ColecoVision needs only the BIOS"

echo "Sound at 44.1 and 48 kHz"
for rate in 44100 48000; do
    BMADAM_SIM_RATE=$rate run sound$rate 60 "" "1000 audio\n1001 quit\n" "${BMADAM_ROMS:-}"
    line=$(grep "audio written" "$OUT/sound$rate/log.txt" | tail -1)
    max=$(echo "$line" | sed 's/.*after write max \([0-9]*\).*/\1/')
    cap=$(grep "sound open" "$OUT/sound$rate/log.txt" | head -1 | sed 's/.*, \([0-9]*\) frames.*/\1/')
    if [ -n "$max" ] && [ -n "$cap" ] && [ "$max" -le $((cap * 90 / 100)) ]; then
        pass "sound$rate: the sound buffer never fills ($max of $cap)"
    else
        fail sound$rate "the sound buffer filled: $line (capacity $cap)"
    fi
    no_underruns sound$rate
done

echo "Menu (F12)"
run menu 60 "" "100 shot before.ppm\n$(key $F12 110)130 shot menu.ppm\n$(key $ESC 140)160 shot after.ppm\n161 quit\n" "${BMADAM_ROMS:-}"
colour menu menu $CYAN 5000 "F12 opens the menu"
differ menu before menu
run padmenu 60 "" '100 pad 0 0\n110 pad 0 0x0100\n114 pad 0 0\n130 shot menu.ppm\n131 quit\n' "${BMADAM_ROMS:-}"
colour padmenu menu $CYAN 5000 "a gamepad's Home opens the menu"

echo "Settings are saved"
# Menu, Machine (four down, past the line), Machine (three down): the
# ColecoVision (one down).
run machine 60 "" "$(key $F12 100)$(downs 4 110)$(key $ENTER 140)$(downs 3 150)$(key $ENTER 170)$(key $DOWN 180)$(key $ENTER 190)230 quit\n"
check_cfg machine bmadam.cfg "^colecovision=1" "Machine: the ColecoVision, saved to bmadam.cfg"
# Menu, Hand Controllers (five down), Hand Controller 1, two down from USB
# Gamepad 1.
run joystick 60 "" "$(key $F12 100)$(downs 5 110)$(key $ENTER 140)$(key $ENTER 150)$(downs 2 160)$(key $ENTER 175)$(key $F12 190)210 quit\n"
check_cfg joystick bmadam.cfg "^joy1=gpio1" "hand controller 1 set to GPIO Joystick 1"
run keyswitch 60 "" "$(key $F11 100)140 quit\n"
check_cfg keyswitch bmadam.cfg "^keyboard_controller=1" "F11 makes the keyboard hand controller 1"

echo "Web UI requests"
run reboot 60 "" '100 webui reboot\n160 quit\n'
check_log reboot "reboot requested" "reboots"
run notafile 60 "" '100 run ./x.txt\n160 quit\n'
check_log notafile "is not a cartridge, disk or data pack" "a file it can't start"

echo "The power key (Pi 400: Fn+F10) shuts down"
run powerkey 60 "" "$(key $POWER 100)160 quit\n"
check_log powerkey "Shutting down" "the power key"
check_log powerkey "power off requested" "powers off"

echo "USB sticks"
# The sticks are usb/, usb2/ and usb3/ here; the card's top folder lists
# a folder for each stick plugged in ("USB:"), and a path in it is the
# stick's (src/port/fswrap.c, usbsticks.c).
mkdir -p "$OUT/usbsticks/usb"
head -c 163840 /dev/zero > "$OUT/usbsticks/usb/game.dsk"
BMADAM_USB=1 run usbsticks 60 "" '100 ls .\n101 stat ./USB:\n102 stat ./USB:/game.dsk\n103 ls ./USB:/\n104 stat ./USB2:\n300 usb 1 0\n360 ls .\n361 stat ./USB:\n400 quit\n'
check_log usbsticks "ls \\.:.* USB:" "the card's top folder lists USB:"
check_log usbsticks "frame 101: stat \\./USB:: dir" "USB: is a folder"
check_log usbsticks "stat \\./USB:/game\\.dsk: file" "and /USB:/game.dsk the stick's file"
check_log usbsticks "ls \\./USB:/: game\\.dsk" "the stick's folder lists its files"
check_log usbsticks "stat \\./USB2:: missing" "no second stick, no USB2:"
check_log usbsticks "frame 361: stat \\./USB:: missing" "the stick pulled out: USB: is gone"
# The web UI starts a file on a stick by the stick's own path, "USB:/x.dsk";
# it goes in as the card's folder for it, /USB:/x.dsk. Pulling the stick
# out takes it out of the drive.
mkdir -p "$OUT/usbstart/usb"
head -c 163840 /dev/zero > "$OUT/usbstart/usb/game.dsk"
BMADAM_USB=1 run usbstart 60 "" '300 run USB:/game.dsk\n400 usb 1 0\n500 quit\n' "${BMADAM_ROMS:-}"
check_log usbstart "Web UI: starting /USB:/game\\.dsk" "the web UI starts a disk on a stick as /USB:/game.dsk"
if [ -n "${BMADAM_ROMS:-}" ]; then
    check_log usbstart "disk drive 1: /USB:/game\\.dsk" "in disk drive 1"
    check_log usbstart "USB stick USB: removed: 1 disk" "pulling the stick out takes it out"
fi

echo "The shortest sound buffer (Pi 4 and 5)"
BMADAM_SOUND_MIN_MS=40 run soundmin 60 "audio_buffer_ms=20" '100 quit\n'
check_log soundmin "sound buffer 20 ms is too short on this Pi; using 40 ms" "audio_buffer_ms=20 is raised to the board's 40 ms"

# ---- With Coleco's ROMs -----------------------------------------------------------

ROMS=${BMADAM_ROMS:-}
MEDIA=${BMADAM_MEDIA:-}
if [ -n "$ROMS" ]; then
    echo "SmartWriter"
    run writer 60 "" "300 shot before.ppm\n320 type hello adam\n400 shot typed.ppm\n$(hold 0x04 410 500)520 shot held.ppm\n521 quit\n" "$ROMS"
    check_log writer "BMAdam: Coleco ADAM" "the ADAM starts"
    check_log writer "view 568x480" "its picture and border, doubled"
    differ writer before typed
    differ writer typed held
    # The repeating 'a': SmartWriter's line grows past what one key draws.
    n1=$(count writer typed 255 255 255)
    n2=$(count writer held 255 255 255)
    if [ "$n2" -gt $((n1 + 200)) ]; then
        pass "writer: a held key repeats"
    else
        fail writer "a held key didn't repeat ($n1 -> $n2 white pixels)"
    fi

    if [ -f "$MEDIA/cpm.dsk" ]; then
        echo "CP/M from a disk, saving a file"
        mkdir -p "$OUT/cpm/disks"
        cp "$MEDIA/cpm.dsk" "$OUT/cpm/disks/cpm.dsk"
        run cpm 60 "" "100 run ./disks/cpm.dsk\n900 text\n910 type save 1 test.com\n$(key $ENTER 1010)1300 text\n1301 quit\n" "$ROMS"
        check_log cpm "disk drive 1: \\./disks/cpm\\.dsk \\(160 blocks\\)" "the disk in drive 1"
        check_text cpm "A0>" "CP/M starts"
        if cmp -s "$MEDIA/cpm.dsk" "$OUT/cpm/disks/cpm.dsk"; then
            fail cpm "SAVE didn't write to the disk image"
        else
            pass "cpm: SAVE writes to the disk image"
        fi
    fi
    if [ -f "$MEDIA/cpm.dsk" ]; then
        echo "FujiNet (Bus over IP): CP/M from a stand-in FujiNet's disk"
        # No disk in BMAdam's drives: fake_fujinet.py connects as
        # FujiNet-PC does and serves cpm.dsk as its D1, and the ADAM
        # starts from it and saves a file on it.
        mkdir -p "$OUT/fujinet"
        cp "$MEDIA/cpm.dsk" "$OUT/fujinet/fujinet.dsk"
        FNPORT=29997
        python3 "$HERE/fake_fujinet.py" $FNPORT "$OUT/fujinet/fujinet.dsk" 60 > "$OUT/fujinet/fake.log" 2>&1 &
        FAKE=$!
        run fujinet 60 "fujinet=1 fujinet_port=$FNPORT" "1200 text\n1210 type save 1 x.com\n$(key $ENTER 1300)1700 quit\n" "$ROMS"
        wait $FAKE
        check_log fujinet "BMAdam: FujiNet connected" "FujiNet connects"
        check_text fujinet "A0>" "CP/M starts from FujiNet's disk"
        if grep -q "[1-9][0-9]* writes" "$OUT/fujinet/fake.log"; then
            pass "fujinet: SAVE writes to FujiNet's disk"
        else
            fail fujinet "SAVE wrote nothing to FujiNet's disk (see out/fujinet/fake.log)"
        fi
    fi
    if [ -f "$MEDIA/buck.ddp" ]; then
        echo "A data pack"
        mkdir -p "$OUT/datapack/datapacks"
        cp "$MEDIA/buck.ddp" "$OUT/datapack/datapacks/"
        run datapack 60 "" "100 run ./datapacks/buck.ddp\n1500 text\n1501 quit\n" "$ROMS"
        check_log datapack "data drive 1: \\./datapacks/buck\\.ddp \\(256 blocks\\)" "the data pack in the data drive"
        check_text datapack "PRESS KEYPAD BUTTON" "Buck Rogers loads from it"
    fi
    if [ -f "$MEDIA/dk.bin" ]; then
        echo "A cartridge"
        for m in adam cv; do
            mkdir -p "$OUT/cart-$m/cartridges"
            cp "$MEDIA/dk.bin" "$OUT/cart-$m/cartridges/"
            cv=0
            [ $m = cv ] && cv=1
            # The numeric keypad's 1 on the ColecoVision; on the ADAM (a
            # cartridge after its game reset), the main keyboard's 1.
            k=$KP1 what="the numeric keypad's 1"
            [ $m = adam ] && k=$ROW1 what="the keyboard's 1"
            run cart-$m 60 "colecovision=$cv" "100 run ./cartridges/dk.bin\n1000 text\n$(hold $k 1010 1030)1300 shot game.ppm\n1301 text\n1302 audio\n1303 quit\n" "$ROMS"
            check_text cart-$m "1 = SKILL 1/ONE PLAYER" "Donkey Kong starts ($m)"
            if sed -n '/frame 1301: screen:$/,/end of screen/p' "$OUT/cart-$m/log.txt" | grep -q SKILL; then
                fail cart-$m "$what didn't start the game"
            else
                pass "cart-$m: $what starts the game"
            fi
            sound_made cart-$m
        done
    fi
    if [ -f "$MEDIA/megacart.rom" ]; then
        echo "A MegaCart"
        mkdir -p "$OUT/megacart/cartridges"
        cp "$MEDIA/megacart.rom" "$OUT/megacart/cartridges/"
        # On a ColecoVision and on an ADAM, with the Super Game Module (the
        # default), which Adventure Island needs; without it, it says so.
        for m in cv adam; do
            mkdir -p "$OUT/megacart-$m/cartridges"
            cp "$MEDIA/megacart.rom" "$OUT/megacart-$m/cartridges/"
            cv=0
            [ $m = cv ] && cv=1
            run megacart-$m 60 "colecovision=$cv" "100 run ./cartridges/megacart.rom\n900 shot a.ppm\n901 quit\n" "$ROMS"
            check_log megacart-$m "K, MegaCart\\)" "taken as a MegaCart ($m)"
            n=$(count megacart-$m a 0 0 0)
            if [ "$n" -lt 250000 ]; then
                pass "megacart-$m: it draws its screen"
            else
                fail megacart-$m "the screen stays black"
            fi
        done
        mkdir -p "$OUT/nosgm/cartridges"
        cp "$MEDIA/megacart.rom" "$OUT/nosgm/cartridges/"
        run nosgm 60 "sgm=0" "100 run ./cartridges/megacart.rom\n900 shot a.ppm\n901 quit\n" "$ROMS"
        if cmp -s "$OUT/nosgm/a.ppm" "$OUT/megacart-adam/a.ppm"; then
            fail nosgm "the same screen without the Super Game Module"
        else
            pass "nosgm: without the Super Game Module it shows something else"
        fi
    fi
else
    echo "(Set BMADAM_ROMS to a folder with the ADAM's ROMs to test the ADAM itself.)"
fi

echo
if [ $FAILED -eq 0 ]; then
    echo "All tests passed."
else
    echo "$FAILED test(s) failed."
fi
exit $((FAILED > 0))
