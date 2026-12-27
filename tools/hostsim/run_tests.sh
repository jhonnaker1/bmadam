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
# buck.ddp (Buck Rogers' data pack), dk.bin (Donkey Kong's cartridge),
# turbo.rom (Turbo, for the steering wheel) and megacart.rom (a cartridge over 32K that needs the Super Game Module,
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

# check_nolog NAME REGEX MESSAGE: the log mustn't contain REGEX
check_nolog() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        fail "$1" "$3 (see out/$1/log.txt)"
    else
        pass "$1: $3"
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

echo "Disk image and data pack blocks (drives_test.c)"
mkdir -p "$OUT/drives"
if (cd "$OUT/drives" && "$HERE/build/drives_test" > log.txt 2>&1); then
    cat "$OUT/drives/log.txt"
else
    cat "$OUT/drives/log.txt"
    fail drives "see out/drives/log.txt"
fi

echo "The keyboard's codes (keymap_test.c)"
mkdir -p "$OUT/keymap"
"$HERE/build/keymap_test" > "$OUT/keymap/log.txt" 2>&1 ||
    fail keymap "see out/keymap/log.txt"
cat "$OUT/keymap/log.txt"

echo "The printer's page (printer_test.c)"
mkdir -p "$OUT/printer"
(cd "$OUT/printer" && "$HERE/build/printer_test" > log.txt 2>&1) ||
    fail printer "see out/printer/log.txt"
grep -E "^(PASS|FAIL)" "$OUT/printer/log.txt"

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
# Menu, Hand Controllers (six down), Hand Controller 1, two down from USB
# Gamepad 1.
run joystick 60 "" "$(key $F12 100)$(downs 6 110)$(key $ENTER 140)$(key $ENTER 150)$(downs 2 160)$(key $ENTER 175)$(key $F12 190)210 quit\n"
check_cfg joystick bmadam.cfg "^joy1=gpio1" "hand controller 1 set to GPIO Joystick 1"
run keyswitch 60 "" "$(key $F11 100)140 quit\n"
check_cfg keyswitch bmadam.cfg "^keyboard_controller=1" "F11 makes the keyboard hand controller 1"

echo "Profiles"
# From the web UI: a new one, its own settings, and back.
run profiles 60 "" "100 profile create Smart BASIC\n105 profile-result\n110 profile rename smart-basic|My BASIC\n115 profile-result\n$(key $F11 120)130 profile list\n135 profile-result\n140 profile switch main\n140 profile switch main\n150 profile-result\n160 profile list\n165 profile-result\n$(key $F11 170)$(key $F11 180)190 profile delete main\n195 profile-result\n200 profile switch nothing\n205 profile-result\n210 profile create  bad\n215 profile-result\n220 profile switch smart-basic\n225 profile-result\n230 profile delete smart-basic\n235 profile-result\n301 quit\n"
check_log profiles "frame 105 profile result: 200" "a new profile"
check_log profiles "\"running\":\"smart-basic\".*\"name\":\"Main\".*\"name\":\"My BASIC\",\"machine\":\"Coleco ADAM\"" "listed, with its new name"
check_cfg profiles profiles/smart-basic/bmadam.cfg "^keyboard_controller=1" "its settings are its own"
check_log profiles "profile request: busy" "one request at a time"
check_log profiles "frame 150 profile result: 200" "back to Main"
check_log profiles "\"running\":\"main\"" "Main runs"
check_cfg profiles bmadam.cfg "^keyboard_controller=0" "Main's settings are in the card's bmadam.cfg"
check_log profiles "frame 195 profile result: 409 Main can't" "Main can't be deleted"
check_log profiles "frame 205 profile result: 409 There is no such" "no such profile"
check_log profiles "frame 225 profile result: 200" "switched without a reboot"
check_log profiles "frame 235 profile result: 409 The running" "the running one can't be deleted"
check_cfg profiles profiles/active.txt "^profile=smart-basic" "the choice is kept"
run profiles 60 "" "50 quit\n"
check_log profiles "profile My BASIC" "started at the next power-on"
echo "profile=gone" > "$OUT/profiles/profiles/active.txt"
run profiles 60 "" "50 profile delete smart-basic\n55 profile-result\n60 quit\n"
check_log profiles "Profile gone can't be read: started Main" "one that is gone: Main instead"
check_log profiles "frame 55 profile result: 200" "deleted"
if [ -e "$OUT/profiles/profiles/smart-basic" ]; then
    fail profiles "a deleted profile's folder is still there"
else
    pass "profiles: its folder is gone"
fi
# Menu, Profiles (five down, past the line): a new one, then Main again
# (first of the list).
run profilemenu 60 "" "$(key $F12 100)$(downs 5 110)138 shot main.ppm\n$(key $ENTER 140)150 shot profiles.ppm\n$(key $DOWN 152)$(key $ENTER 160)170 type games\n$(key $ENTER 220)$(key $ENTER 235)$(key $UP 245)$(key $ENTER 255)265 shot list.ppm\n$(key $UP 270)$(key $ENTER 280)400 shot after.ppm\n401 quit\n"
check_log profilemenu "new profile games" "Profiles > New from the Settings Now"
check_cfg profilemenu profiles/active.txt "^profile=main" "Profiles > Switch to"
check_log profilemenu "BMAdam: profile Main" "the machine starts again as it"

echo "The web UI's drives with nothing running"
run nodrive 60 "" '100 slots\n100 media 1 ./x.dsk\n105 media-result\n110 quit\n'
check_log nodrive "slot 1: empty \(off\)" "the drives are shown as not connected"
check_log nodrive "media result: no drive" "and nothing goes in"

echo "The clock and Sync Time Now in the Network menu"
# Menu, Network (nine down, past the line), Sync Time Now (eight down).
BMADAM_IP=192.0.2.1 run clock 60 "" "$(key $F12 100)$(downs 9 110)$(key $ENTER 160)$(downs 8 170)210 shot unset.ppm\n$(key $ENTER 220)250 shot syncing.ppm\n350 shot set.ppm\n$(key $ENTER 360)390 shot again.ppm\n490 shot done.ppm\n500 quit\n"
check_log clock "clock sync asked for" "Sync Time Now asks for the time"
differ clock unset syncing
differ clock syncing set
differ clock set again
same clock set done
check_nolog clock "reboot requested" "nothing else is chosen"
run clockoff 60 "" "$(key $F12 100)$(downs 9 110)$(key $ENTER 160)$(downs 8 170)$(key $ENTER 210)240 shot off.ppm\n250 quit\n"
check_nolog clockoff "clock sync asked for" "not without a network"

echo "Wi-Fi settings changed in the menu keep the Wi-Fi key"
# Menu, Network (nine down), Wi-Fi Country (four down): GB. wifi NAME PSK WHAT
wifi() {
    mkdir -p "$OUT/$1"
    printf 'country=US\n\nnetwork={\n\tssid="Home"\n\tpsk=%s\n\tkey_mgmt=WPA-PSK\n}\n' "$2" > "$OUT/$1/wpa_supplicant.conf"
    run "$1" 60 "" "$(key $F12 100)$(downs 9 110)$(key $ENTER 160)$(downs 4 170)$(key $ENTER 195)$(key 0x2a 200)$(key 0x2a 205)210 type GB\n$(key $ENTER 230)260 quit\n"
    check_cfg "$1" wpa_supplicant.conf "^country=GB" "the country changed"
    if grep -qF "psk=$2" "$OUT/$1/wpa_supplicant.conf"; then
        pass "$1: $3"
    else
        fail "$1" "the key was spoiled (see out/$1/wpa_supplicant.conf)"
    fi
}
# As wpa_passphrase writes it, not in quotes.
wifi wifikey 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef "a key of 64 hex digits kept"
wifi wifiquote '"pass"word1"' "a password with a quote in it kept"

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

echo "The updater (tools/update/test/run_tests.py tests more of it)"
# A card with version 0.0.1's files, one of them changed by the user, and a
# zip with version 99.0.0's.
mkdir -p "$OUT/update/disks" "$OUT/update-new/disks" "$OUT/update-old"
echo "old kernel" > "$OUT/update/kernel_2712.img"
echo "old readme" > "$OUT/update/README.txt"
echo "disable_overscan=1" > "$OUT/update/config.txt"
: > "$OUT/update/disks/a.dsk"
: > "$OUT/update-history.txt"
gen() { python3 "$ROOT/tools/update/gen_update_manifest.py" "$@" --history "$OUT/update-history.txt" > /dev/null; }
cp "$OUT/update"/*.img "$OUT/update"/*.txt "$OUT/update-old/"
gen release --stage "$OUT/update-old" --version v0.0.1 --update-history
echo "gpu_mem=64" >> "$OUT/update/config.txt"
echo "new kernel" > "$OUT/update-new/kernel_2712.img"
echo "new readme" > "$OUT/update-new/README.txt"
echo "disable_overscan=0" > "$OUT/update-new/config.txt"
echo "disks go here" > "$OUT/update-new/disks/README.txt"
gen package --stage "$OUT/update-new" --version v99.0.0 --out "$OUT/update/bmadam-update.zip"
PGDN=0x4e
# Not now (one up from the last row): the machine starts, nothing changes.
run update 60 "" "100 shot list.ppm\n110 media 1 disks/a.dsk\n120 media-result\n125 profile create No\n130 profile-result\n135 profile list\n140 profile-result\n145 webui capture\n150 capture-result\n$(key $PGDN 160)170 shot end.ppm\n$(key $UP 175)$(key $ENTER 185)400 shot after.ppm\n401 quit\n"
check_log update "update: /bmadam-update\.zip found" "a waiting update is found"
check_log update "view 640x480" "its screen"
check_log update "media result: updating" "no disks from the web UI on it"
check_log update "frame 130 profile result: 409" "nor new profiles"
check_log update "frame 140 profile result: 200" "but their list"
check_log update "screen capture result: failed" "nor screen captures"
check_log update "BIOS \\(OS7\\.ROM\\) isn't in" "Not Now goes on to start the machine"
if [ -e "$OUT/update/bmadam-update.zip" ]; then
    pass "update: the zip stays for next time"
else
    fail update "the zip has gone after Not Now"
fi
check_cfg update kernel_2712.img "^old kernel" "Not Now changes nothing"
# Update now (another one up), and yes.
run update 60 "" "$(key $PGDN 100)$(key $UP 110)$(key $UP 120)$(key $ENTER 130)150 shot sure.ppm\n$(key $ENTER 160)300 shot done.ppm\n$(key $ENTER 310)700 quit\n"
check_log update "[Rr]eboot" "then it reboots"
check_cfg update kernel_2712.img "^new kernel" "the new kernel"
check_cfg update README.txt "^new readme" "and files"
check_cfg update disks/README.txt "disks go here" "and a new one"
check_cfg update config.txt "^gpu_mem=64" "a changed file is kept"
check_cfg update backup/kernel/vdev/kernel_2712.img "^old kernel" "the old kernel is backed up"
if [ -e "$OUT/update/bmadam-update.zip" ] || [ -e "$OUT/update/update_tmp" ]; then
    fail update "the zip or update_tmp is still there"
else
    pass "update: the zip and its working files are gone"
fi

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

    echo "The printer"
    # SmartWriter starts as a typewriter: what is typed is printed at once.
    run typewriter 60 "" "300 type Hello ADAM\n$(key $ENTER 400)410 type two\n600 quit\n" "$ROMS"
    check_log typewriter "Printer: printing to .*printouts/000001-adam\.txt" "typing starts a printout"
    check_cfg typewriter printouts/000001-adam.txt "^ +Hello ADAM$" "with what was typed"
    check_cfg typewriter printouts/000001-adam.txt "^ +two$" "and its next line"
    # Digits: SmartWriter reads the keypad too, and mustn't get them twice.
    # One held is on the ADAM's repeat, and an e that bounces is one e.
    run digits 60 "" "$(k=300; for d in 0x1e 0x1f 0x20 0x21 0x22 0x23 0x24 0x25 0x26 0x27 0x2d 0x2e; do hold $d $k $((k + 9)); k=$((k + 13)); done)480 key 0x08 1\n484 key 0x08 0\n485 key 0x08 1\n490 key 0x08 0\n$(key $ENTER 500)1100 quit\n" "$ROMS"
    check_cfg digits printouts/000001-adam.txt "^ +1234567890-=e$" "each digit once, and a bounced key once"
    check_log digits "Keyboard: .* 1 of them ignored .* same key again 1[67] ms" "which is counted in the log"
    # Its word processor (Esc): PRINT (Page Down), Smart Key V twice.
    F5=0x3e
    run print 60 "" "$(key 0x29 300)400 type one line that is long enough to be printed on two lines, the second of them backwards\n$(key $ENTER 1000)$(key 0x4e 1050)$(key $F5 1200)$(key $F5 1400)2500 quit\n" "$ROMS"
    if [ "$(cat "$OUT/print/printouts/000001-adam.txt" 2>/dev/null)" = "$(printf '         one line that is long enough to be printed on two lines, the\n         second of them backwards')" ]; then
        pass "print: SmartWriter's word processor prints a page"
    else
        fail print "not the page typed (see out/print/printouts)"
    fi
    run noprinter 60 "printer=0" "300 type Hello ADAM\n600 quit\n" "$ROMS"
    if [ -e "$OUT/noprinter/printouts" ]; then
        fail noprinter "printer=0 still prints"
    else
        pass "noprinter: printer=0 is no printer"
    fi

    echo "The mouse as a spinner"
    # A cartridge that shows OS 7's spinner counters (its UPDATE_SPINNER does
    # the counting) and hand controller 1's left button (00 is pressed).
    mkdir -p "$OUT/spinner"
    python3 - "$OUT/spinner/spin.rom" <<'PY'
import sys
rom = bytearray(b'\xff' * 0x2000)
def at(a, h):
    b = bytes.fromhex(h)
    rom[a - 0x8000:a - 0x8000 + len(b)] = b
at(0x8000, '55AA')                    # starts at once, without the title
at(0x800A, '3080')                    # at 8030
at(0x801E, 'C3A080')                  # RST 38: 80A0
at(0x8021, 'ED45')                    # NMI: RETN
at(0x8030, '31B973 ED56 AF 32EB73 32EC73'       # LD SP; IM 1; counters 0
           '3E06D3BF 3E82D3BF FB'               # names at 1800; EI
           'AFD3BF 3E58D3BF'                    # 8043: write there
           '3AEB73 CD8080 3AEC73 CD8080'        # the counters
           'D3C0 DBFC E640 CD8080 18E2')        # the button; again
at(0x8080, 'F5 0F0F0F0F CD8980 F1'              # A in hex digits
           'E60F C690 27 CE40 27 D3BE C9')
at(0x80A0, 'F5E5 CD881F E1F1 FB C9')            # UPDATE_SPINNER
open(sys.argv[1], 'wb').write(rom)
PY
    # spin CMDLINE MOVES WANT WHAT
    spin() {
        run spinner 60 "colecovision=1 cartridge=spin.rom $1" "$2 500 text\n501 quit\n" "$ROMS"
        check_text spinner "^$3" "$4"
    }
    spin "mouse=spinner1" "300 mouse 40 -80 0\n" F60040 "right counts controller 1's down, by 4s"
    spin "mouse=spinner1" "300 mouse 3 0 0\n310 mouse 3 0 0\n320 mouse 3 0 1\n" FE0000 "slow moves add up, and the button"
    spin "mouse=spinner2 mouse_speed=fast" "300 mouse -9 0 1\n" 000440 "controller 2's, fast, the other way"
    spin "mouse=roller" "300 mouse 20 -12 0\n" FBFD40 "the roller controller turns both"
    spin "mouse=spinner1 mouse_reverse=1" "300 mouse 40 0 0\n" 0A0040 "the other way round"
    spin "mouse=spinner1" "$(key $F12 300)320 mouse 400 0 0\n$(key $F12 340)400 mouse 4 0 0\n" FF0040 "not what it moved while the menu was open"
    spin "mouse=wheel" "300 mouse 40 -80 1\n" F60000 "the steering wheel and its pedal"
    if [ -f "$MEDIA/turbo.rom" ]; then
        # Turbo reads hand controller 2's keypad: the wheel is in port 1.
        mkdir -p "$OUT/turbo"
        cp "$MEDIA/turbo.rom" "$OUT/turbo/"
        run turbo 60 "colecovision=1 cartridge=turbo.rom mouse=wheel" "900 text\n$(hold $KP1 910 925)1300 text\n1301 quit\n" "$ROMS"
        check_text turbo "1 = SKILL 1" "Turbo asks for a skill"
        if sed -n '/frame 1300: screen:$/,/end of screen/p' "$OUT/turbo/log.txt" | grep -q SKILL; then
            fail turbo "the keypad's 1 didn't start it"
        else
            pass "turbo: with the steering wheel the keypad's 1 starts it"
        fi
    fi
    spin "" "300 mouse 40 40 1\n" 000040 "nothing unless it is chosen"

    echo "Screen captures (Shift+F12, and the web UI's)"
    # capture FRAME: Shift+F12.
    capture() { printf '%d key 0xe1 1\\n' "$1"; key $F12 $(($1 + 10)); printf '%d key 0xe1 0\\n' $(($1 + 14)); }
    mkdir -p "$OUT/capture/screencaptures" "$OUT/capture/disks"
    echo other > "$OUT/capture/screencaptures/000007-other-game.png"
    head -c 163840 /dev/zero > "$OUT/capture/disks/My Game (1).dsk"
    run capture 60 "" "300 shot clean.ppm\n310 key 0xe1 1\n320 key $F12 1\n322 key $F12 0\n324 key 0xe1 0\n335 shot saved.ppm\n600 shot after.ppm\n$(capture 610)650 media 1 ./disks/My Game (1).dsk\n655 media-result\n700 webui capture\n700 capture-result\n700 webui capture\n705 capture-result\n$(key $F12 720)740 shot menu.ppm\n741 webui capture\n746 capture-result\n760 shot menu2.ppm\n$(key $ESC 770)800 quit\n" "$ROMS"
    check_log capture "Screen capture saved: .*/screencaptures/000008-adam\.png" "numbered after the highest there"
    check_log capture "Screen capture saved: .*/screencaptures/000009-adam\.png" "the next one"
    check_log capture "screen capture result: pending" "the web UI waits for the file"
    check_log capture "screen capture request: busy" "one web UI request at a time"
    check_log capture "screen capture result: 000010-my-game-1\.png" "the web UI gets the name, with the disk's"
    check_log capture "screen capture result: 000011-my-game-1\.png" "one while the menu is open"
    same capture menu menu2
    differ capture clean saved
if python3 - "$OUT/capture" <<'PY'
import struct, sys, zlib
root = sys.argv[1]
def png(path):
    d = open(path, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n'
    at, chunks = 8, {}
    while at < len(d):
        n, kind = struct.unpack('>I4s', d[at:at + 8])
        body = d[at + 8:at + 8 + n]
        assert struct.unpack('>I', d[at + 8 + n:at + 12 + n])[0] == zlib.crc32(kind + body)
        chunks[kind] = body
        at += 12 + n
    assert kind == b'IEND'
    w, h, bits, mode = struct.unpack('>IIBB', chunks[b'IHDR'][:10])
    raw, pal = zlib.decompress(chunks[b'IDAT']), chunks[b'PLTE']
    line = w // 2 + 1
    assert (bits, mode, len(pal), len(raw)) == (4, 3, 48, h * line)
    out = bytearray()
    for y in range(h):
        assert raw[y * line] == 0
        for b in raw[y * line + 1:(y + 1) * line]:
            out += pal[(b >> 4) * 3:(b >> 4) * 3 + 3] + pal[(b & 15) * 3:(b & 15) * 3 + 3]
    return w, h, out
_, size, _, frame = open(root + '/clean.ppm', 'rb').read().split(b'\n', 3)
for name in ('000008-adam', '000009-adam'):
    w, h, picture = png('%s/screencaptures/%s.png' % (root, name))
    assert size == b'%d %d' % (w, h), (size, w, h)
    # The display has 5, 6 and 5 bits of each colour.
    masks = (0xf8, 0xfc, 0xf8)
    assert all((a ^ b) & masks[i % 3] == 0 for i, (a, b) in enumerate(zip(picture, frame)))
assert open(root + '/screencaptures/000007-other-game.png').read() == 'other\n'
PY
then
    pass "capture: the PNGs are the ADAM's picture, without the message"
else
    fail "capture" "wrong PNGs (see out/capture/screencaptures)"
fi
    mkdir -p "$OUT/capturefail"
    touch "$OUT/capturefail/screencaptures"
    run capturefail 60 "" '100 webui capture\n100 capture-result timeout\n110 webui capture\n120 capture-result\n130 quit\n' "$ROMS"
    check_log capturefail "screen capture result: timed out" "the web UI can give up"
    check_log capturefail "screen capture result: failed" "the web UI hears of a failure"
    check_log capturefail "Cannot open .*screencaptures" "a failure is logged"

    echo "Drives and the cartridge slot from the web UI"
    mkdir -p "$OUT/webmedia"
    for d in "Game a" "Game b" other; do head -c 163840 /dev/zero > "$OUT/webmedia/$d.dsk"; done
    head -c 262144 /dev/zero > "$OUT/webmedia/tape.ddp"
    head -c 8192 /dev/zero > "$OUT/webmedia/cart.rom"
    LONG="Long Name of the Kind that TOSEC Gives - With (1984)(Coleco)(US)(Disk 1 of 2)[with a note after it].dsk"
    cp "$OUT/webmedia/other.dsk" "$OUT/webmedia/$LONG"
    echo "not a disk" > "$OUT/webmedia/broken.dsk"
    echo text > "$OUT/webmedia/read.txt"
    run webmedia 60 "" "300 slots\n300 media 1 Game a.dsk\n300 media 2 other.dsk\n300 media-result\n305 media-result\n306 slots\n310 media 1 Game b.dsk\n315 media-result\n316 slots\n320 media 1 broken.dsk\n325 media-result\n326 slots\n330 media 1 read.txt\n335 media-result\n336 media 3 SD:/Game b.dsk\n338 media-result\n339 slots\n340 media 3 ./Game b.dsk\n345 media-result\n346 slots\n350 media 2 other.dsk\n355 media-result\n360 media 2\n365 media-result\n366 slots\n$(key $F12 380)400 media 2 other.dsk\n420 media-result\n421 slots\n430 media 1 Game a.dsk\n430 media-result timeout\n440 slots\n450 media 5 tape.ddp\n455 media-result\n456 media 5 other.dsk\n458 media-result\n460 media 4 $LONG\n465 media-result\n466 slots\n467 media 6 tape.ddp\n468 media-result\n469 slots\n470 quit\n" "$ROMS"
    check_log webmedia "frame 300 slot 1: empty$" "the drives start empty"
    check_log webmedia "media request: busy" "one change at a time"
    check_log webmedia "media result: pending" "the web UI waits for it"
    check_log webmedia "frame 306 slot 1: Game a\.dsk" "a disk goes in drive 1"
    check_log webmedia "frame 316 slot 1: Game b\.dsk" "another takes its place"
    check_log webmedia "media result: unreadable" "a file that isn't a disk is refused"
    check_log webmedia "frame 326 slot 1: Game b\.dsk" "and the disk before stays in"
    check_log webmedia "media result: wrong kind" "other types of file are refused"
    # There is no SD: on the PC, so this one can't be read.
    check_log webmedia "frame 339 slot 1: Game b\.dsk" "one that can't go in another drive stays where it was"
    check_log webmedia "frame 346 slot 3: \./Game b\.dsk" "a disk goes in drive 3"
    check_log webmedia "frame 346 slot 1: empty" "moved from drive 1"
    check_log webmedia "frame 366 slot 2: empty" "drive 2 is ejected"
    check_log webmedia "frame 421 slot 2: other\.dsk" "it closes the menu, and is done"
    check_log webmedia "media result: timed out" "the web UI can give up"
    check_log webmedia "frame 440 slot 1: empty" "and then nothing is changed"
    check_log webmedia "frame 466 slot 5: tape\.ddp" "a data pack in the data drive, and no disk"
    check_log webmedia "frame 469 slot 6: tape\.ddp" "data drive 2 has the data pack"
    check_log webmedia "frame 469 slot 5: empty" "moved from data drive 1"
    check_cfg webmedia bmadam.cfg "^datapack2=tape\.ddp" "and the settings keep it"
    check_log webmedia "frame 466 slot 4: Long Name.*after it\]\.dsk" "a long name"
    check_nolog webmedia "Web UI: (restart|starting)" "the ADAM isn't restarted"
    check_cfg webmedia bmadam.cfg "^disk2=other\.dsk" "the settings keep the disks"
    check_cfg webmedia bmadam.cfg "^disk4=Long Name.*after it\]\.dsk$" "and the long name, whole"
    run webmedia 60 "" "100 slots\n100 media 7 cart.rom\n105 media-result\n106 slots\n110 media 7\n115 media-result\n116 slots\n120 quit\n" "$ROMS"
    check_log webmedia "frame 106 slot 7: cart\.rom" "a cartridge goes in"
    check_log webmedia "frame 116 slot 7: empty" "and comes out"
    run webmediacv 60 "colecovision=1" "100 slots\n101 media 1 ../webmedia/other.dsk\n105 media-result\n106 media 7 ../webmedia/cart.rom\n110 media-result\n111 slots\n120 quit\n" "$ROMS"
    check_log webmediacv "slot 1: empty \(off\)" "a ColecoVision has no drives"
    check_log webmediacv "media result: no drive" "so no disk goes in"
    check_log webmediacv "frame 111 slot 7: .*cart\.rom" "but a cartridge does"

    echo "A profile's own machine and media"
    run profiledisk 60 "" "100 profile create Disks\n105 profile-result\n110 media 1 ../webmedia/other.dsk\n120 media-result\n125 profile switch main\n130 profile-result\n140 slots\n150 profile switch disks\n155 profile-result\n165 slots\n170 profile list\n175 profile-result\n176 quit\n" "$ROMS"
    check_log profiledisk "frame 140 slot 1: empty" "Main's drives are its own"
    check_log profiledisk "frame 165 slot 1: .*other\.dsk" "a profile's disk is put back"
    check_log profiledisk "\"drive\":\"Drive 1\",\"image\":\"other\.dsk\"" "and is in the list"
    # A new machine starts its clock from 0 on a card that has run a while.
    run newadam 60 "" "100 profile create One\n110 profile-result\n600 profile switch main\n610 profile-result\n900 quit\n" "$ROMS"
    check_log newadam "frame 610 profile result: 200" "a new ADAM after ten seconds"
    check_nolog newadam "audio underrun" "runs at full speed at once"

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
        # A quick press of the keyboard's 1 is the keypad's, as it doesn't
        # read the keyboard.
        run datapack2 60 "datapack=../datapack/datapacks/buck.ddp" "1400 shot a.ppm\n1500 shot b.ppm\n$(hold $ROW1 1501 1504)1800 shot c.ppm\n1801 quit\n" "$ROMS"
        same datapack2 a b
        differ datapack2 b c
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
