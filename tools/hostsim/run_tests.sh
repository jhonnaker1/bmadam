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
# NEWHARD: the menu makes a new 40 MB hard drive. Disks and Data Packs, Hard Drive
# 1 (six down), New Blank Hard Drive (one down: Take It Away can't be chosen), the
# size there and a name.
newhard() {
    printf '%s' "$(key $F12 100)$(downs 1 110)$(key $ENTER 130)$(downs 6 140)$(key $ENTER 230)$(downs 1 240)$(key $ENTER 300)$(key $ENTER 370)380 type My Drive\n$(key $ENTER 460)"
}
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

echo "Opcode's cartridge board (supercart_test.c)"
mkdir -p "$OUT/supercart"
(cd "$OUT/supercart" && "$HERE/build/supercart_test" > log.txt 2>&1) ||
    fail supercart "see out/supercart/log.txt"
grep "^PASS\|^FAIL" "$OUT/supercart/log.txt"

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

echo "Cheats (cheats_test.c)"
mkdir -p "$OUT/cheats"
(cd "$OUT/cheats" && "$HERE/build/cheats_test" > log.txt 2>&1) ||
    [ -s "$OUT/cheats/log.txt" ] || fail cheats "cheats_test didn't run"
cat "$OUT/cheats/log.txt"
FAILED=$((FAILED + $(grep -c "^FAIL" "$OUT/cheats/log.txt")))
echo "Bulletin boards' screens (bbs_text_test.c)"
mkdir -p "$OUT/bbs_text"
"$HERE/build/bbs_text_test" > "$OUT/bbs_text/log.txt" 2>&1 ||
    fail bbs_text "see out/bbs_text/log.txt"
cat "$OUT/bbs_text/log.txt"

echo "The 80-column terminal (h19_test.c)"
mkdir -p "$OUT/h19"
"$HERE/build/h19_test" > "$OUT/h19/log.txt" 2>&1 ||
    fail h19 "see out/h19/log.txt"
cat "$OUT/h19/log.txt"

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
# Menu, Network (eleven down, past the line), Sync Time Now (eight down).
BMADAM_IP=192.0.2.1 run clock 60 "" "$(key $F12 100)$(downs 11 110)$(key $ENTER 160)$(downs 8 170)210 shot unset.ppm\n$(key $ENTER 220)250 shot syncing.ppm\n350 shot set.ppm\n$(key $ENTER 360)390 shot again.ppm\n490 shot done.ppm\n500 quit\n"
check_log clock "clock sync asked for" "Sync Time Now asks for the time"
differ clock unset syncing
differ clock syncing set
differ clock set again
same clock set done
check_nolog clock "reboot requested" "nothing else is chosen"
run clockoff 60 "" "$(key $F12 100)$(downs 11 110)$(key $ENTER 160)$(downs 8 170)$(key $ENTER 210)240 shot off.ppm\n250 quit\n"
check_nolog clockoff "clock sync asked for" "not without a network"

echo "Wi-Fi settings changed in the menu keep the Wi-Fi key"
# Menu, Network (eleven down), Wi-Fi Country (four down): GB. wifi NAME PSK WHAT
wifi() {
    mkdir -p "$OUT/$1"
    printf 'country=US\n\nnetwork={\n\tssid="Home"\n\tpsk=%s\n\tkey_mgmt=WPA-PSK\n}\n' "$2" > "$OUT/$1/wpa_supplicant.conf"
    run "$1" 60 "" "$(key $F12 100)$(downs 11 110)$(key $ENTER 160)$(downs 4 170)$(key $ENTER 195)$(key 0x2a 200)$(key 0x2a 205)210 type GB\n$(key $ENTER 230)260 quit\n"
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
    check_log typewriter "ADAM printer: printing to .*printouts/000001-adam\.txt" "typing starts a printout"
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

    echo "The parallel printer card"
    # A disk that starts a program which prints as the ADAM's programs do: it
    # waits for bit 0 of port 40H, then writes the character there.
    mkdir -p "$OUT/parallel"
    python3 - "$OUT/parallel/print.dsk" <<'PY'
import sys
text = b'\x1b@\x0eHello card\x14\r\nTwo\r\n\x1bK\x08\x01' + b'\xaa' * 264 + b'\r\n'
# It ends at a byte of FFH.
text += b'\xff'
code = bytes.fromhex('F3 3100D8 21 0000 7E 3C 28FE 3D F5 DB40 E601 28FA F1 D340 23 18EE')
where = 0xC800 + len(code)          # the boot block is loaded at C800H
code = code[:5] + where.to_bytes(2, 'little') + code[7:]
open(sys.argv[1], 'wb').write((code + text).ljust(160 * 1024, b'\0'))
PY
    run parallel 60 "disk1=print.dsk" "700 quit\n" "$ROMS"
    check_cfg parallel printouts/000001-print.txt "^Hello card$" "a program's text, without its printer codes"
    check_cfg parallel printouts/000001-print.txt "^Two$" "and its next line"
    check_log parallel "Parallel printer: printing to .*000001" "which the log names as the card's"
    check_log parallel "a picture, saved to .*printouts/000002-print.png" "and the page with its picture"
    if python3 - "$OUT/parallel/printouts/000002-print.png" <<'PY'
import struct, sys, zlib
png = open(sys.argv[1], 'rb').read()
w, h = struct.unpack('>II', png[16:24])
at, data = 8, b''
while at < len(png):
    n, = struct.unpack('>I', png[at:at + 4])
    if png[at + 4:at + 8] == b'IDAT':
        data += png[at + 8:at + 8 + n]
    at += n + 12
line = 1 + (w + 7) // 8
page = zlib.decompress(data)
# The third line of the page: 264 dots at 60 to the inch, 90 from the edge.
row = page[line * 123 + 1:line * 124]
black = [x for x in range(w) if row[x >> 3] & 0x80 >> (x & 7)]
sys.exit(not (w == 3060 and h == 3960 and black[0] == 87 and black[-1] == 90 + 263 * 6 + 3))
PY
    then
        pass "parallel: which is where it should be"
    else
        fail parallel "the picture isn't where it should be"
    fi
    # With FujiNet the ADAM's printer is FujiNet's, but not this one.
    run parallelfuji 60 "disk1=../parallel/print.dsk fujinet=1 fujinet_port=9961" "700 quit\n" "$ROMS"
    check_cfg parallelfuji printouts/000001-print.txt "^Hello card$" "with FujiNet on too"
    # The menu: Machine (four down), Parallel Printer Card (nine down).
    run noparallel 60 "disk1=../parallel/print.dsk" "$(key $F12 20)$(downs 4 30)$(key $ENTER 60)$(downs 9 70)$(key $ENTER 110)$(key $F12 130)800 quit\n" "$ROMS"
    check_cfg noparallel bmadam.cfg "^printer_card=0" "Parallel Printer Card: off, saved to bmadam.cfg"
    if [ -e "$OUT/noparallel/printouts" ]; then
        fail noparallel "printer_card=0 still prints"
    else
        pass "noparallel: and then nothing is saved"
    fi

    echo "Block numbers"
    # A disk that reads its block 1 with something in the number's upper half, as
    # PowerPAINT does, and writes block 2 so: the ADAM's drives don't look there.
    # It prints Y for each that went well (EOS's read and write a block), else N.
    mkdir -p "$OUT/blocknumber"
    python3 - "$OUT/blocknumber/block.dsk" <<'PY'
import sys
read = bytes.fromhex('3E04 01BEBE 110100 2100D4 CDF3FC')
write = bytes.fromhex('3E04 01BEBE 110200 2100D4 CDF6FC')
wrong = bytes.fromhex('3E04 010000 110101 2100D8 CDF3FC')      # there is no block 257
# Sent to the parallel printer: Y when Z is set, else N.
say = bytes.fromhex('F5 DB40 E601 28FA F1 3E59 2802 3E4E D340')
code = read + say + write + say + wrong + say + bytes.fromhex('F3 18FE')
disk = bytearray(160 * 1024)
disk[:len(code)] = code
disk[1024:2048] = b'block one ' * 102 + b'....'
open(sys.argv[1], 'wb').write(disk)
PY
    run blocknumber 60 "disk1=block.dsk" "900 quit\n" "$ROMS"
    check_cfg blocknumber printouts/000001-block.txt "^YYN$" "the upper half of a block's number doesn't matter, the lower does"
    if [ "$(dd if="$OUT/blocknumber/block.dsk" bs=1024 skip=2 count=1 2> /dev/null | head -c 9)" = "block one" ]; then
        pass "blocknumber: and it was written where it should be"
    else
        fail blocknumber "the block wasn't written"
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
    # A gamepad's: its stick (pushed all the way two steps a frame, and slower
    # the less it is), and its D-pad only if it has no stick.
    STICK="300 axis 0 65535 32768\n310 axis 0 32768 32768\n"
    pad() { spin "joy1=usb1 $1" "10 pad 0 0\n10 axis 0 32768 32768\n$2" "$3" "$4"; }
    pad "pad_spinner=spinner" "$STICK" EC0040 "a gamepad's stick to the right, ten frames"
    pad "pad_spinner=spinner" "300 axis 0 18884 32768\n310 axis 0 32768 32768\n" 060040 "pushed less, and to the left"
    pad "pad_spinner=spinner" "300 axis 0 36000 30000\n400 axis 0 32768 32768\n" 000040 "not when it only isn't quite in the middle"
    pad "pad_spinner=spinner pad_speed=slow mouse_reverse=1" "$STICK" 0A0040 "slow, the other way"
    pad "pad_spinner=roller" "300 axis 0 65535 65535\n310 axis 0 32768 32768\n" EC1440 "as the roller controller"
    pad "pad_spinner=spinner" "300 pad 0 0x8000\n310 pad 0 0\n" 000040 "the D-pad stays the hand controller's"
    pad "pad_spinner=wheel" "300 pad 0 0x8000\n300 axis 0 -1 -1\n310 pad 0 0\n" EC0040 "it is the wheel without a stick"
    pad "" "$STICK" 000040 "and no gamepad's unless it is chosen"

    echo "The modem"
    # A disk that does as ADAMLink II: starts the 8251 at 5EH, dials 555-1234 in pulses
    # of its DTR, waits for the carrier and shows what comes; at the ">" it sends "hi"
    # and a Return, and once the carrier has gone, a "*".
    MODEMPORT=29996
    mkdir -p "$OUT/modem"
    python3 - "$OUT/modem/call.dsk" <<'PY'
import sys
code, labels, uses = bytearray(), {}, []
org = 0xC800
def b(h): code.extend(bytes.fromhex(h))
def label(n): labels[n] = org + len(code)
def word(op, n): b(op); uses.append((len(code), n)); b('0000')
def rel(op, n): b(op); uses.append((len(code), '~' + n)); b('00')
b('F3 3100D8')
for v in (0x80, 0x80, 0x40, 0xCF, 0x25): b('3E%02X D35F' % v)
b('3E06 D3BF 3E82 D3BF AF D3BF 3E58 D3BF')                          # the names, from the top
b('0E0A'); word('CD', 'wait')                   # a second
b('3E27 D35F 0E0A'); word('CD', 'wait')
word('21', 'number')
label('digit'); b('7E 23 B7'); rel('28', 'dialled'); b('47')
label('pulse'); b('3E25 D35F 0E3C'); word('CD', 'ms'); b('3E27 D35F 0E28'); word('CD', 'ms')
rel('10', 'pulse'); b('0E08'); word('CD', 'wait'); rel('18', 'digit')
label('dialled'); b('DB5F 17'); rel('30', 'dialled')     # a carrier
label('talk'); b('DB5F 17'); rel('30', 'gone'); b('DB5F E602'); rel('28', 'talk')
b('DB5E D3BE FE3E'); rel('20', 'talk')
word('21', 'answer')
label('say'); b('7E 23 B7'); rel('28', 'talk'); b('47')
label('full'); b('DB5F E604'); rel('28', 'full'); b('78 D35E'); rel('18', 'say')
label('gone'); b('3E2A D3BE 3E25 D35F'); label('end'); rel('18', 'end')
label('wait'); b('C5 0E64'); word('CD', 'ms'); b('C1 0D'); rel('20', 'wait'); b('C9')   # C tenths
label('ms'); b('C5'); label('ms1'); b('06FF'); label('ms2'); b('00'); rel('10', 'ms2'); b('0D')
rel('20', 'ms1'); b('C1 C9')                    # C times 1.2 ms
label('number'); b('05 05 05 01 02 03 04 00')
label('answer'); b('68 69 0D 00')
for at, n in uses:
    if n[0] == '~':
        code[at] = (labels[n[1:]] - org - at - 1) & 0xFF
    else:
        code[at:at + 2] = labels[n].to_bytes(2, 'little')
open(sys.argv[1], 'wb').write(bytes(code).ljust(160 * 1024, b'\0'))
PY
    printf "# Numbers\n\n555-1234 127.0.0.1:$MODEMPORT The Test Board\n555-0000 127.0.0.1:1 Nobody" > "$OUT/modem/phonebook.txt"
    python3 "$HERE/fake_bbs.py" $MODEMPORT > "$OUT/modem/bbs.log" &
    BBS=$!
    export BMADAM_IP=127.0.0.1
    run modem 60 "disk1=call.dsk modem_speed=1200" "2500 text\n2501 quit\n" "$ROMS"
    wait $BBS
    check_log modem "Modem: Calling The Test Board" "the number a program dials is looked up"
    check_log modem "Modem: Connected: The Test Board" "and called"
    check_text modem "WELCOME.*>HIBYE\*" "it is told what comes, and when they hang up"
    # Its answers (DO ECHO once, WILL TERMINAL-TYPE, WONT NAWS, the type), then "hi"
    # and telnet's CR NUL.
    if grep -q "^fffd01fffb18fffc1ffffa180044554d42fff068690d00$" "$OUT/modem/bbs.log"; then
        pass "modem: telnet is answered for it, and what it sends arrives"
    else
        fail modem "not what the board should get (see out/modem/bbs.log)"
    fi
    check_log modem "Modem: The Test Board has hung up" "the log has the end of the call"
    printf "555-1234 127.0.0.1:$MODEMPORT/ansi The Test Board" > "$OUT/modem/phonebook.txt"
    python3 "$HERE/fake_bbs.py" $MODEMPORT > "$OUT/modem/bbs.log" &
    BBS=$!
    run modem 60 "disk1=call.dsk modem_speed=1200" "2500 text\n2501 quit\n" "$ROMS"
    wait $BBS
    # WILL NAWS and 80 by 24, and another type.
    if grep -q "^fffd01fffb18fffb1ffffa1f00500018fff0fffa1800414e5349fff068690d00$" "$OUT/modem/bbs.log"; then
        pass "modem: /ansi in the phone book tells the board of 80 columns and ANSI"
    else
        fail modem "not what the board should get with /ansi (see out/modem/bbs.log)"
    fi
    printf "555-1234 127.0.0.1:1 Nobody" > "$OUT/modem/phonebook.txt"
    run modem 60 "disk1=call.dsk" "2000 text\n2001 quit\n" "$ROMS"
    check_log modem "Modem: Nobody doesn't answer" "a board that isn't there"
    rm "$OUT/modem/phonebook.txt"
    run modem 60 "disk1=call.dsk" "2000 text\n2001 quit\n" "$ROMS"
    check_log modem "Modem: 5551234 isn't in phonebook.txt" "a number nobody has"
    # Menu, Network (eleven down), Modem (eleven down), Add a Number (two down).
    run modem 60 "disk1=none" "$(key $F12 300)$(downs 11 310)$(key $ENTER 420)$(downs 11 430)$(key $ENTER 550)560 shot a.ppm\n$(downs 2 570)$(key $ENTER 610)620 type 555-9\n$(key $ENTER 680)700 type bbs.example.com:2323\n$(key $ENTER 850)870 type My Board\n$(key $ENTER 950)$(downs 1 970)$(key $ENTER 990)1010 shot b.ppm\n1011 quit\n" "$ROMS"
    check_cfg modem phonebook.txt "^555-9 bbs.example.com:2323/text My Board$" "a number added in the menu"
    differ modem a b
    unset BMADAM_IP

    echo "The memory expander"
    # A disk that starts a program writing each 64K bank's number (port 42H)
    # into it, from the 32nd down, and showing how many kept theirs, in hex.
    # Then what FFFE of the last bank held before that: 5A once it has run,
    # as it writes that when it has shown it.
    mkdir -p "$OUT/expander"
    python3 - "$OUT/expander/banks.dsk" <<'PY'
import sys
code = bytearray()
labels, calls = {}, []
def at(name):
    labels[name] = 0xC800 + len(code)
def op(h, name=None):
    code.extend(bytes.fromhex(h))
    if name:
        calls.append((len(code), name))
        code.extend(b'\0\0')
op('F3 3100D8 3EC0D3BF 3E81D3BF DBBF')          # DI; LD SP; no VDP interrupt
op('3E02D37F 061F')                             # the expander in the low half
at('write')
op('78 D342 320040 05'); op('F2', 'write')      # B's bank: (4000) = B
op('01001F')                                    # C counts, B from 31
at('count')
op('78 D342 3A0040 B8 2001 0C 05'); op('F2', 'count')
op('79 3200D1 3D D342 3AFE7F 3201D1 3E5A 32FE7F')
op('3E03D37F 21ED45 222180')                    # OS 7 and RAM; NMI: RETN
op('CD851F CD7F1F')                             # MODE_1, LOAD_ASCII
op('210018 110003 3E20 CD821F')                 # the names: spaces
op('210020 112000 3EF0 CD821F')                 # the colours
op('01C001 CDD91F 010407 CDD91F')               # the screen on
op('3E42D3BF 3E58D3BF')
op('3A00D1'); op('CD', 'hex'); op('3E20D3BE')
op('3A01D1'); op('CD', 'hex')
at('stop')
op('C3', 'stop')
at('hex')
op('F5 0F0F0F0F'); op('CD', 'digit'); op('F1')
at('digit')
op('E60F C690 27 CE40 27 D3BE C9')
for where, name in calls:
    code[where:where + 2] = labels[name].to_bytes(2, 'little')
assert len(code) <= 512
open(sys.argv[1], 'wb').write(code.ljust(160 * 1024, b'\0'))
PY
    for want in "64 01" "256 04" "512 08" "1024 10" "2048 20" "300 04" "5000 20" "0 01"; do
        run expander 60 "disk1=banks.dsk memory_expander=${want% *}" "600 text\n601 quit\n" "$ROMS"
        check_text expander "${want#* } 00" "memory_expander=${want% *}: $((0x${want#* })) banks"
    done
    run expander 60 "disk1=banks.dsk" "600 text\n601 quit\n" "$ROMS"
    check_text expander "01 00" "without the setting: 64K"
    # Menu, Machine (four down), Memory Expander (five down): 256K; then the
    # same menu's Computer Reset (the main menu opens where it was left).
    run expander 60 "disk1=banks.dsk" "$(key $F12 600)$(downs 4 610)$(key $ENTER 640)$(downs 5 650)$(key $ENTER 680)685 shot list.ppm\n$(key $DOWN 690)$(key $ENTER 700)1300 text\n$(key $F12 1310)$(key $ENTER 1350)1355 shot menu.ppm\n$(key $ENTER 1360)1900 text\n1901 quit\n" "$ROMS"
    check_cfg expander bmadam.cfg "^memory_expander=256" "Memory Expander: 256K, saved to bmadam.cfg"
    check_text expander "04 00" "the ADAM starts again with it, empty"
    check_text expander "04 5A" "a computer reset keeps what is in it"
    echo "The expansion ROM"
    # A ROM of the test's own, 4K, that the ADAM finds by its first two bytes. It
    # shows a line of text, which it reads from its last copy in the 32K.
    mkdir -p "$OUT/exprom/roms" "$OUT/exprom/roms/a"
    python3 - "$OUT/exprom/roms/a/own.rom" <<'PY'
import sys
text = b'THE EXPANSION ROM RUNS'
code = bytes.fromhex('6699 F3 DBBF 3ED0 D3BF 3E81 D3BF 3E00 D3BF 3E82 D3BF 3E00 D3BF 3E40 D3BF'
                     '210001 06FF 7E D3BE 23 00 00 10F8 18FE').replace(b'\x21\x00\x01\x06\xff',
                     b'\x21\x00\xf1\x06' + bytes([len(text)]))
open(sys.argv[1], 'wb').write((code.ljust(0x100, b'\0') + text).ljust(4096, b'\xff'))
PY
    run exprom 60 "expansion_rom=./roms/a/own.rom" "300 text\n301 quit\n" "$ROMS"
    check_text exprom "THE EXPANSION ROM RUNS" "expansion_rom=: the ADAM starts it"
    run exprom 60 "expansion_rom=./roms/a/own.rom colecovision=1" "300 text\n301 quit\n" "$ROMS"
    check_nolog exprom "THE EXPANSION ROM RUNS|expansion ROM" "a ColecoVision has none"
    head -c 32768 /dev/zero > "$OUT/exprom/roms/a/zero.rom"
    run exprom 60 "expansion_rom=./roms/a/zero.rom" "300 text\n301 quit\n" "$ROMS"
    check_log exprom "expansion_rom=./roms/a/zero.rom can't be used" "what isn't one is refused"
    # Menu, Machine (four down), Expansion ROM (six down), Put In, the folder a, own.rom.
    # A snapshot is saved, then the ROM is taken out again.
    run exprom 60 "" "$(key $F12 100)$(downs 4 110)$(key $ENTER 150)$(downs 6 160)$(key $ENTER 230)235 shot menu.ppm\n$(key $ENTER 240)245 shot folder.ppm\n$(key $ENTER 250)260 shot files.ppm\n$(key $ENTER 270)600 text\n610 key 0xe0 1\n$(key $F12 615)620 key 0xe0 0\n$(key $F12 700)$(key $ENTER 710)$(downs 6 715)742 shot machine.ppm\n$(key $ENTER 745)748 shot out.ppm\n$(key $DOWN 750)$(key $ENTER 760)1100 text\n1101 quit\n" "$ROMS"
    check_log exprom "expansion ROM ./roms/a/own.rom \\(4K\\)" "put in from the menu"
    check_text exprom "THE EXPANSION ROM RUNS" "and started"
    check_log exprom "Snapshot saved" "a snapshot with it"
    check_cfg exprom bmadam.cfg "^expansion_rom=$" "Take It Out, saved to bmadam.cfg"
    # (Snapshots is seven down, Restore the Latest its second.)
    BACK="$(key $F12 100)$(downs 7 110)$(key $ENTER 190)$(key $DOWN 200)$(key $ENTER 210)"
    run exprom 60 "" "80 text\n${BACK}400 text\n401 quit\n" "$ROMS"
    check_log exprom "went back to a snapshot" "the snapshot opens without the ROM in"
    check_cfg exprom bmadam.cfg "^expansion_rom=./roms/a/own.rom$" "and puts it in"
    check_text exprom "THE EXPANSION ROM RUNS" "as it was"
    rm "$OUT/exprom/roms/a/own.rom" "$OUT/exprom/bmadam.cfg"
    run exprom 60 "" "${BACK}400 quit\n" "$ROMS"
    check_log exprom "Its expansion ROM isn't there" "or says that the ROM is gone"
    # SmartWriter's ROM, below the folder in the same list, is no expansion ROM.
    run exprom 60 "" "$(key $F12 100)$(downs 4 110)$(key $ENTER 150)$(downs 6 160)$(key $ENTER 230)$(key $ENTER 240)$(key $DOWN 250)$(key $ENTER 260)300 shot refused.ppm\n301 quit\n" "$ROMS"
    check_log exprom "wp_r80.rom isn't an expansion ROM|WRITER.ROM isn't an expansion ROM" "SmartWriter's ROM is refused"
    echo "Cheats in the menu"
    # A cartridge of the test's own: it shows LIVES 5, one less with each press of the
    # fire button, and has a counter that never stands still.
    mkdir -p "$OUT/cheat/cartridges" "$OUT/cheat/cheats"
    python3 - "$OUT/cheat/cartridges/Lives(Test).rom" <<'PY'
import sys
b = bytearray(0x4000)
b[0:12] = bytes.fromhex('55AA 0000 0000 0000 0000 2480')
b[0x21:0x23] = b'\xed\x45'
text = b'LIVES '
code = bytes.fromhex('F3 31B973 3E05 328270'
                     '3E00 D3BF 3E80 D3BF 3E80 D3BF 3E81 D3BF 3E00 D3BF 3E82 D3BF'
                     '3E00 D3BF 3E40 D3BF 210081 0606 7E D3BE 23 10FA')
loop = bytes.fromhex('219070 34 3E06 D3BF 3E40 D3BF 3A8270 C630 D3BE D3C0 DBFC E640')
code += loop + bytes([0x20, 256 - len(loop) - 2])
tail = bytes.fromhex('218270 35 DBFC E640 28FA')
code += tail + bytes([0x18, 256 - len(loop) - 2 - len(tail) - 2])
b[0x24:0x24 + len(code)] = code
b[0x100:0x106] = text
open(sys.argv[1], 'wb').write(b)
PY
    printf 'cheats = 1\ncheat0_desc = "Lots of Lives (Turn OFF at the end of the level)"\ncheat0_address = "130"\ncheat0_value = "9"\ncheat0_memory_search_size = "2"\ncheat0_address_bit_position = "15"\ncheat0_cheat_type = "1"\ncheat0_handler = "1"\n' > "$OUT/cheat/cheats/Lives (USA, Europe).cht"
    CART="colecovision=1 cartridge=./cartridges/Lives(Test).rom"
    FIRE=0x2c
    CHEATS="$(key $F12 100)$(downs 6 110)$(key $ENTER 145)"
    # Cheats is six down (a ColecoVision has no disks nor game reset in the menu).
    run cheat 60 "$CART" "80 text\n$(hold $FIRE 82 90)95 text\n${CHEATS}150 shot menu.ppm\n$(key $ENTER 155)160 shot long.ppm\n$(key $ENTER 165)$(key $F12 175)200 text\n$(hold $FIRE 205 215)230 text\n231 quit\n" "$ROMS"
    check_text cheat "LIVES 5" "the test's cartridge runs"
    check_log cheat "cheat on: Lots of Lives .*\(7082H = 9\) for Lives\(Test\)" "a RetroArch file by the game's name"
    lives() { sed -n "/frame $2: screen:\$/,/end of screen/p" "$OUT/$1/log.txt" | sed -n 's/.*LIVES \(.\).*/\1/p'; }
    is_lives() {
        local n; n=$(lives $1 $2)
        if [ "$n" = "$3" ]; then pass "$1: $4"; else fail "$1" "$4: LIVES $n, not $3, at $2"; fi
    }
    is_lives cheat 95 4 "a life is lost without it"
    is_lives cheat 230 9 "and none with it"
    # The finder: start (Find a Cheat is two down from the only cheat), lose a life, down
    # by 1 (it opens there), and what is left is the place.
    rm "$OUT/cheat/cheats/"*
    OPEN() { printf '%s' "$(key $F12 $1)$(key $ENTER $(($1 + 10)))$(key $ENTER $(($1 + 20)))"; }
    run cheat 60 "$CART" "${CHEATS}150 shot none.ppm\n$(key $ENTER 160)165 shot find.ppm\n$(key $ENTER 170)$(hold $FIRE 190 200)$(OPEN 210)240 shot search.ppm\n$(key $ENTER 250)255 shot found.ppm\n$(key $F12 260)$(hold $FIRE 280 290)$(OPEN 300)$(key $ENTER 330)335 shot found2.ppm\n$(downs 8 340)$(key $ENTER 380)385 shot keep.ppm\n$(key 0x2a 390)395 type 7\n$(key $ENTER 405)410 type Seven\n$(key $ENTER 440)460 text\n$(hold $FIRE 470 480)500 text\n501 quit\n" "$ROMS"
    check_log cheat "cheat on: Seven \(7082H = 7\)" "the finder finds the lives"
    is_lives cheat 460 7 "and keeps them"
    is_lives cheat 500 7 "as they were"
    check_cfg cheat "cheats/Lives(Test) (BMAdam).cht" '^cheat0_address = "130"$' "saved as RetroArch has it"
    # It is there the next time, off, and goes with the cartridge; not with another version.
    run cheat 60 "$CART" "${CHEATS}$(key $ENTER 155)$(key $F12 165)200 text\n201 quit\n" "$ROMS"
    is_lives cheat 200 7 "there the next time"
    cp "$OUT/cheat/cartridges/Lives(Test).rom" "$OUT/cheat/keep.rom"
    printf 'x' | dd of="$OUT/cheat/cartridges/Lives(Test).rom" bs=1 seek=12000 conv=notrunc 2>/dev/null
    run cheat 60 "$CART" "${CHEATS}150 shot other.ppm\n$(key $F12 165)200 text\n201 quit\n" "$ROMS"
    is_lives cheat 200 5 "not for another version of the cartridge"
    cp "$OUT/cheat/keep.rom" "$OUT/cheat/cartridges/Lives(Test).rom"
    # Delete a Cheat (four down): the file goes with its last one.
    run cheat 60 "$CART" "${CHEATS}$(downs 3 155)$(key $ENTER 175)180 shot delete.ppm\n$(key $ENTER 185)190 shot confirm.ppm\n$(key 0x52 195)$(key $ENTER 200)220 quit\n" "$ROMS"
    if [ -e "$OUT/cheat/cheats/Lives(Test) (BMAdam).cht" ]; then
        fail cheat "Delete a Cheat left the file"
    else
        pass "cheat: Delete a Cheat"
    fi
    echo "The 80-column unit"
    # Disks that start a program sending to a serial card's 2651, first at 54H
    # and then at 4CH: some text on line 1 and line 25, and ESC Z, of whose
    # answer it sends the last letter. eve.dsk goes on to ESC g.
    mkdir -p "$OUT/columns"
    python3 - "$OUT/columns" <<'PY'
import sys
code, labels, calls = bytearray(), {}, []
def at(name):
    labels[name] = 0xC800 + len(code)
def op(h, name=None):
    code.extend(bytes.fromhex(h))
    if name:
        calls.append((len(code), name))
        code.extend(b'\0\0')
op('F3 3100D8')                                 # DI; LD SP
op('0E54'); op('CD', 'go'); op('0E4C'); op('CD', 'go')
at('stop')
op('C3', 'stop')
at('go')                                        # the card at port C
op('0C0C0C ED78 AF ED79 0D 3E4E ED79 3E3F ED79 0C 3E27 ED79 0D0D0D')
op('21', 'text'); op('CD', 'string')
op('0603')                                      # three bytes come back
at('receive')
op('0C')
at('wait')
op('ED78 E602'); op('CA', 'wait')
op('0D ED78 05'); op('C2', 'receive')
op('CD', 'send'); op('21', 'end')
at('string')
op('7E B7 C8 23'); op('CD', 'send'); op('C3', 'string')
at('send')
op('57 0C')
at('busy')
op('ED78 E601'); op('CA', 'busy')
op('0D ED51 C9')
at('text')
code += b'\x1bE\x1bx1\x1bY8 Line 25\x1bH\x0780 columns: \x1bZ\0'
at('end')
for where, name in calls:
    code[where:where + 2] = labels[name].to_bytes(2, 'little')
for name, end in (('orphanware', b'\0'), ('eve', b'\x1bg\0')):
    assert len(code + end) <= 512
    open('%s/%s.dsk' % (sys.argv[1], name), 'wb').write((code + end).ljust(160 * 1024, b'\0'))
PY
    columns() { sed -n 's/.*view \([0-9]*x[0-9]*\) .*/\1/p' "$OUT/columns/log.txt" | uniq | tr '\n' ' '; }
    views() { if [ "$(columns)" = "$1" ]; then pass "columns: $2"; else fail columns "$2: $(columns)"; fi; }
    run columns 60 "disk1=orphanware.dsk" "600 text\n601 quit\n" "$ROMS"
    views "568x480 " "without a unit the ADAM's screen stays"
    shift_f11() { printf '%d key 0xe1 1\\n%d key %s 1\\n%d key %s 0\\n%d key 0xe1 0\\n' $1 $(($1 + 2)) $F11 $(($1 + 4)) $F11 $(($1 + 6)); }
    run columns 60 "disk1=orphanware.dsk columns80=orphanware" "10 shot first.ppm\n600 text\n601 audio\n605 key 0xe1 1\n607 key $F12 1\n609 key $F12 0\n611 key 0xe1 0\n900 shot unit.ppm\n$(shift_f11 910)1200 shot adam.ppm\n$(shift_f11 1210)1500 shot again.ppm\n1501 quit\n" "$ROMS"
    check_text columns "^80 columns: K$" "Orphanware's shows what is sent, and answers"
    check_text columns "^Line 25$" "line 25"
    check_log columns "Screen capture saved" "a screen capture of it"
    sound_made columns
    views "568x480 640x500 568x480 640x500 " "shown by itself, and with Shift+F11"
    differ columns unit adam
    check_nolog columns "keyboard_controller" "Shift+F11 isn't F11"
    if python3 - "$OUT/columns" <<'PY'
import glob, sys, zlib
d = open(glob.glob(sys.argv[1] + '/screencaptures/*.png')[0], 'rb').read()
i = d.index(b'IDAT')
raw = zlib.decompress(d[i + 4:i + 4 + int.from_bytes(d[i - 4:i], 'big')])
pal = d[d.index(b'PLTE') + 4:]
assert len(raw) == 500 * 321, len(raw)
size, frame = open(sys.argv[1] + '/unit.ppm', 'rb').read().split(b'\n', 3)[1::2]
assert size == b'640 500', size
wrong = 0
for y in range(500):
    for x in range(640):
        b = raw[y * 321 + 1 + x // 2]
        c = pal[(b & 15 if x & 1 else b >> 4) * 3:][:3]
        p = frame[(y * 640 + x) * 3:][:3]
        wrong += any((s ^ t) & 0xf8 for s, t in zip(c, p))
assert wrong <= 160, wrong                      # the cursor may be in one only
PY
    then
        pass "columns: the capture is its picture"
    else
        fail columns "the capture isn't its picture"
    fi
    run columns 60 "disk1=eve.dsk columns80=eve" "600 text\n$(shift_f11 610)700 text\n701 quit\n" "$ROMS"
    check_text columns "^80 columns: K$" "Eve's does too"
    views "568x480 640x500 568x480 640x500 " "and ESC g shows the ADAM's screen"
    # Computer Reset (two down).
    run columns 60 "disk1=orphanware.dsk columns80=orphanware" "$(key $F12 600)$(downs 2 610)$(key $ENTER 640)800 quit\n" "$ROMS"
    # (The unit's view comes back with the menu closed, before the reset.)
    views "568x480 640x500 640x460 640x500 568x480 640x500 " "a reset shows the ADAM's, until the program starts"
    # Menu, Machine (four down), 80-Column Unit (fourteen down): Orphanware.
    run columns 60 "disk1=orphanware.dsk" "$(key $F12 600)$(downs 4 610)$(key $ENTER 650)$(downs 14 660)$(key $ENTER 770)775 shot list.ppm\n$(key $DOWN 780)$(key $ENTER 790)$(key $F12 800)810 quit\n" "$ROMS"
    check_cfg columns bmadam.cfg "^columns80=orphanware" "80-Column Unit: Orphanware, saved to bmadam.cfg"
    echo "The clock card"
    # A disk that starts a program showing the 13 digits of the Eve clock as
    # the card gives them (ports 48H-4BH; seconds first, the units before the
    # tens), and then setting it to 1988-02-29 15:09:26.
    mkdir -p "$OUT/clockcard"
    python3 - "$OUT/clockcard/clock.dsk" <<'PY'
import sys
code = bytearray()
labels, calls = {}, []
def at(name):
    labels[name] = 0xC800 + len(code)
def op(h, name=None):
    code.extend(bytes.fromhex(h))
    if name:
        calls.append((len(code), name))
        code.extend(b'\0\0')
op('F3 3100D8 3EC0D3BF 3E81D3BF DBBF')          # DI; LD SP; no VDP interrupt
op('3E03D37F 21ED45 222180')                    # OS 7 and RAM; NMI: RETN
op('CD851F CD7F1F')                             # MODE_1, LOAD_ASCII
op('210018 110003 3E20 CD821F')                 # the names: spaces
op('210020 112000 3EF0 CD821F')                 # the colours
op('01C001 CDD91F 010407 CDD91F')               # the screen on
op('3E42D3BF 3E58D3BF')
op('3E91D34B 3E10D34A 0E00')                    # port A in; hold; digit 0
at('read')
op('3E30D34A 79D349 0000 DB48 D3BE 0C 79 FE0D'); op('C2', 'read')
op('3E80D34A D34B 0E00'); op('21', 'digits')    # port A out
at('set')
op('3E10D34A 79D349 7ED348 3E50D34A 3E80D34A 23 0C 79 FE0D'); op('C2', 'set')
op('3E91D34B')
at('stop')
op('C3', 'stop')
at('digits')
op('06 02 09 00 05 0D 01 09 02 02 04 08 08')
for where, name in calls:
    code[where:where + 2] = labels[name].to_bytes(2, 'little')
assert len(code) <= 512
open(sys.argv[1], 'wb').write(code.ljust(160 * 1024, b'\0'))
PY
    # The simulator's network says 2026-12-28 21:42 (21 hours, with the marks
    # for PM and 24 hours: 1 and >). The menu: Machine (four down), then its
    # Computer Reset, or Clock Card (nine down).
    BMADAM_CLOCK=1 run clockcard 60 "disk1=clock.dsk" "600 text\n$(key $F12 610)$(downs 4 620)$(key $ENTER 650)$(key $ENTER 680)1300 text\n1301 quit\n" "$ROMS"
    check_text clockcard "241>1822162" "the network's time, as the Eve card gives it"
    check_text clockcard "905=1922488" "the time a program set, after a computer reset"
    run clockcard 60 "disk1=clock.dsk" "600 text\n601 quit\n" "$ROMS"
    check_text clockcard "0008410106" "without a network: from 2026-01-01"
    run clockcard 60 "disk1=clock.dsk" "$(key $F12 600)$(downs 4 610)$(key $ENTER 640)$(downs 11 648)690 shot menu.ppm\n$(key $ENTER 700)720 shot off.ppm\n721 quit\n" "$ROMS"
    check_cfg clockcard bmadam.cfg "^clock=0" "Clock Card: off, saved to bmadam.cfg"
    differ clockcard menu off
    run clockcard 60 "disk1=clock.dsk clock=0" "600 text\n601 quit\n" "$ROMS"
    if grep -q "1922488\|1822162\|0008410106" "$OUT/clockcard/log.txt"; then
        fail "clock=0" "there is a clock"
    else
        pass "clock=0: no clock card"
    fi
    # Its speech: a ROM made up here, 64 jumps to silence, then one that is none.
    mkdir -p "$OUT/speechroms"
    cp "$ROMS"/* "$OUT/speechroms/"
    rm -f "$OUT/speechroms/"*al2.bin
    python3 -c 'import sys; sys.stdout.buffer.write(bytes([0x17, 0]) * 64 + bytes(1920))' > "$OUT/speechroms/SP0256-AL2.BIN"
    run speech 60 "" "60 quit\n" "$OUT/speechroms"
    check_log speech "ROM .*SP0256-AL2.BIN" "the speech chip's ROM is found"
    check_nolog speech "isn't an SP0256" "and is taken"
    head -c 2048 /dev/zero > "$OUT/speechroms/SP0256-AL2.BIN"
    run nospeech 60 "" "60 quit\n" "$OUT/speechroms"
    check_log nospeech "isn't an SP0256-AL2's" "one that isn't its is not"
    # Menu, Sound (ten down), Speech Volume (one down), one down from 100%.
    run speechvolume 60 "" "$(key $F12 100)$(downs 10 110)$(key $ENTER 160)$(downs 1 170)$(key $ENTER 180)$(downs 1 190)$(key $ENTER 200)220 quit\n" "$ROMS"
    check_cfg speechvolume bmadam.cfg "^speech_volume=75" "Speech Volume: 75%"
    echo "The speech synthesizer"
    # A disk that starts a program showing the ADAM Speech Synthesizer's status
    # (port 44H) after its reset (45H), right after a sound is sent (43H), and
    # some time later. The ROM is made up: 64 jumps to silence.
    mkdir -p "$OUT/synth" "$OUT/synthroms"
    cp "$ROMS"/* "$OUT/synthroms/"
    rm -f "$OUT/synthroms/"*al2.bin
    python3 - "$OUT/synth/synth.dsk" "$OUT/synthroms/al2.bin" <<'PY'
import sys
code = bytearray()
labels, calls = {}, []
def at(name):
    labels[name] = 0xC800 + len(code)
def op(h, name=None):
    code.extend(bytes.fromhex(h))
    if name:
        calls.append((len(code), name))
        code.extend(b'\0\0')
op('F3 3100D8 3EC0D3BF 3E81D3BF DBBF')          # DI; LD SP; no VDP interrupt
op('3E03D37F 21ED45 222180')                    # OS 7 and RAM; NMI: RETN
op('CD851F CD7F1F')                             # MODE_1, LOAD_ASCII
op('210018 110003 3E20 CD821F')                 # the names: spaces
op('210020 112000 3EF0 CD821F')                 # the colours
op('01C001 CDD91F 010407 CDD91F')               # the screen on
op('AFD345'); op('CD', 'wait'); op('DB44 F5')
op('3E01D343 DB44 F5'); op('CD', 'wait'); op('DB44 F5')
op('3E42D3BF 3E58D3BF')
op('F1 67 F1 6F F1 E5'); op('CD', 'hex'); op('E1 7D E5'); op('CD', 'hex')
op('E1 7C'); op('CD', 'hex')
at('stop')
op('C3', 'stop')
at('hex')
op('F5 0F0F0F0F'); op('CD', 'digit'); op('F1'); op('CD', 'digit')
op('3E20D3BE C9')
at('digit')
op('E60F C690 27 CE40 27 D3BE C9')
at('wait')
op('010000')
at('waiting')
op('0B 78 B1'); op('C2', 'waiting'); op('C9')
for where, name in calls:
    code[where:where + 2] = labels[name].to_bytes(2, 'little')
assert len(code) <= 512
open(sys.argv[1], 'wb').write(code.ljust(160 * 1024, b'\0'))
open(sys.argv[2], 'wb').write(bytes([0x17, 0]) * 64 + bytes(1920))
PY
    # The menu: Machine (four down), Speech Synthesizer (twelve down).
    run synth 60 "disk1=synth.dsk" "700 text\n$(key $F12 710)$(downs 4 720)$(key $ENTER 750)$(downs 12 760)820 shot menu.ppm\n$(key $ENTER 830)850 shot off.ppm\n851 quit\n" "$OUT/synthroms"
    check_text synth "FE FF FE" "ready, full, ready"
    check_cfg synth bmadam.cfg "^synthesizer=0" "Speech Synthesizer: off, saved to bmadam.cfg"
    differ synth menu off
    run nosynth 60 "disk1=../synth/synth.dsk synthesizer=0" "700 text\n701 quit\n" "$OUT/synthroms"
    check_text nosynth "FF FF FF" "synthesizer=0: nothing there"
    run mutesynth 60 "disk1=../synth/synth.dsk" "700 text\n701 quit\n" "$ROMS"
    check_text mutesynth "FE FE FE" "without the ROM: always ready"
    echo "The F18A"
    # A cartridge that unlocks an F18A, asks which chip there is (status register
    # 1), has the F18A's own processor write a byte into its memory, and shows
    # what it found: in 80 columns with an F18A, in 40 without.
    mkdir -p "$OUT/f18a"
    python3 - "$OUT/f18a/f18a.rom" <<'PY'
import sys
code = bytearray()
def op(h):
    code.extend(bytes.fromhex(h))
def reg(r, v):
    op('3E%02X D3BF 3E%02X D3BF' % (v, 0x80 | r))
def vram(a, data):                              # LD A,n; OUT (BEH),A for each
    op('3E%02X D3BF 3E%02X D3BF' % (a & 255, 0x40 | a >> 8))
    for b in data:
        op('3E%02X D3BE' % b)
op('F3 31FF73')
reg(1, 0x80)
reg(57, 0x1C); reg(57, 0x1C)                    # unlocked
reg(15, 1); op('DBBF 57'); reg(15, 0)           # D: the chip's status 1
op('AFD3BF 3E40D3BF 210008')                    # clear 2K: the names
clear = 0x8024 + len(code)
op('3E20 D3BE 2B 7CB5 C2'); code.extend(clear.to_bytes(2, 'little'))
op('7A E6F0 FEE0 C2'); jump = len(code); op('0000')
vram(0x1000, bytes.fromhex('0200 2A00  D800 1100  0340'))   # LI R0,2A00H; MOVB R0,@1100H; IDLE
reg(54, 0x10); reg(55, 0x00)                    # it runs from 1000H
reg(0, 0x04); reg(1, 0x50); reg(2, 0); reg(7, 0xF4)
vram(80 + 65, b'F18A 80 COLUMNS')
op('AFD3BF 3E11D3BF 00000000 DBBE 57 3EA0D3BF 3E40D3BF 7A D3BE')  # 1100H shown at 160
op('18FE')
code[jump:jump + 2] = (0x8024 + len(code)).to_bytes(2, 'little')
reg(0, 0); reg(1, 0x50); reg(2, 0); reg(7, 0xF4)
vram(40, b'NO F18A')
op('18FE')
head = bytearray(0x24)
head[0:2] = b'\x55\xAA'                          # no title screen
head[0x0A:0x0C] = (0x8024).to_bytes(2, 'little')
head[0x21:0x24] = bytes.fromhex('ED4500')       # the NMI: RETN
open(sys.argv[1], 'wb').write((head + code).ljust(8192, b'\xFF'))
PY
    for m in cv adam; do
        cv=0; start="100 run ./f18a.rom\n"
        [ $m = cv ] && cv=1
        mkdir -p "$OUT/f18a-$m"
        cp "$OUT/f18a/f18a.rom" "$OUT/f18a-$m/"
        run f18a-$m 60 "colecovision=$cv video_chip=f18a" "${start}500 text\n501 shot a.ppm\n502 webui capture\n520 capture-result\n530 quit\n" "$ROMS"
        check_text f18a-$m "^ {65}F18A 80 COLUMNS" "found, and 80 columns ($m)"
        check_text f18a-$m "^\\*" "its processor ran ($m)"
        f=$(ls "$OUT/f18a-$m/screencaptures/"*.png 2>/dev/null | head -1)
        if file "$f" 2>/dev/null | grep -q "568 x 480, 8-bit colormap"; then
            pass "f18a-$m: a screen capture"
        else
            fail f18a-$m "a screen capture"
        fi
    done
    # The menu: Machine (four down), Video Chip (thirteen down), the first of two.
    run nof18a 60 "colecovision=1 cartridge=../f18a/f18a.rom" "400 text\n401 quit\n" "$ROMS"
    check_text nof18a "NO F18A" "the TMS9928A isn't taken for one"
    run f18amenu 60 "" "$(key $F12 400)$(downs 4 410)$(key $ENTER 450)$(downs 13 460)$(key $ENTER 570)$(key $DOWN 580)$(key $ENTER 590)1000 shot a.ppm\n1001 text\n1002 quit\n" "$ROMS"
    check_cfg f18amenu bmadam.cfg "^video_chip=f18a" "Video Chip: F18A, saved to bmadam.cfg"
    check_log f18amenu "F18A video" "the ADAM starts with it"
    # The same picture as the TMS9928A's, but for the colours themselves.
    run f18asame 60 "" "600 shot a.ppm\n601 quit\n" "$ROMS"
    if python3 - "$OUT/f18asame/a.ppm" "$OUT/f18amenu/a.ppm" <<'PY'
import sys
a, b = (open(f, 'rb').read().split(b'\n', 3)[3] for f in sys.argv[1:])
pairs = {(a[i:i + 3], b[i:i + 3]) for i in range(0, len(a), 3)}
sys.exit(not (len(a) == len(b) and len(pairs) > 5 and len({x for x, y in pairs}) == len(pairs)))
PY
    then
        pass "f18a: SmartWriter's picture is the same with either chip"
    else
        fail f18a "SmartWriter's picture differs"
    fi
    echo "The Super Action Controller"
    # A disk that starts a program showing the controller ports' bytes (each
    # port with the stick's strobe, then the keypad's) and the key OS 7's
    # DECODER makes of hand controller 1's keypad (0F none). The values wanted
    # are what the same disk shows in MAME with its Super Action Controller.
    mkdir -p "$OUT/superaction"
    python3 - "$OUT/superaction/ports.dsk" <<'PY'
import sys
code = bytearray()
labels, calls = {}, []
def at(name):
    labels[name] = 0xC800 + len(code)
def op(h, name=None):
    code.extend(bytes.fromhex(h))
    if name:
        calls.append((len(code), name))
        code.extend(b'\0\0')
op('F3 3100D8 3EC0D3BF 3E81D3BF DBBF')          # DI; LD SP; no VDP interrupt
op('3E03D37F 21ED45 222180')                    # OS 7 and RAM; NMI: RETN
op('CD851F CD7F1F')                             # MODE_1, LOAD_ASCII
op('210018 110003 3E20 CD821F')                 # the names: spaces
op('210020 112000 3EF0 CD821F')                 # the colours
op('01C001 CDD91F 010407 CDD91F')               # the screen on
at('loop')
op('D3C0'); op('CD', 'wait'); op('DBFC 3200D1 DBFF 3202D1')
op('D380'); op('CD', 'wait'); op('DBFC 3201D1 DBFF 3203D1')
op('210100 CD791F 7D 3204D1')                   # DECODER
op('3E42D3BF 3E58D3BF 2100D1 0605')             # the five bytes, in hex
at('byte')
op('7E'); op('CD', 'hex'); op('3E20D3BE 23 05'); op('C2', 'byte')
op('C3', 'loop')
at('hex')
op('F5 0F0F0F0F'); op('CD', 'digit'); op('F1')
at('digit')
op('E60F C690 27 CE40 27 D3BE C9')
at('wait')
op('0614 10FE C9')
for where, name in calls:
    code[where:where + 2] = labels[name].to_bytes(2, 'little')
assert len(code) <= 512                         # one sector: no interleave
open(sys.argv[1], 'wb').write(code.ljust(160 * 1024, b'\0'))
PY
    # super CMDLINE INPUT WANT WHAT
    super() {
        run superaction 60 "disk1=ports.dsk $1" "$2 700 text\n701 quit\n" "$ROMS"
        check_text superaction "$3" "$4"
    }
    sac="super_action1=1 super_action2=1 keyboard_controller=1"
    super "$sac" "" "7F 7F 7F 7F 0F" "nothing pressed"
    super "$sac" "600 pad 0 0x0001\n" "3F 7F 7F 7F 0F" "A is the first button"
    super "$sac" "600 pad 0 0x0002\n" "7F 3F 7F 7F 0F" "B is the second"
    super "$sac" "600 pad 0 0x0004\n" "7F 74 7F 7F 0F" "X is the third"
    super "$sac" "600 pad 0 0x0008\n" "7F 78 7F 7F 0F" "Y is the fourth"
    super "$sac" "600 pad 0 0x000c\n" "7F 70 7F 7F 0F" "the third and fourth together"
    super "$sac" "600 pad 0 0x0005\n" "3F 74 7F 7F 0F" "the first and third"
    super "$sac" "600 pad 0 0x000a\n" "7F 38 7F 7F 0F" "the second and fourth"
    super "$sac" "600 pad 0 0x1008\n" "7E 78 7F 7F 0F" "the fourth with the stick up"
    super "$sac" "600 pad 1 0x0004\n" "7F 7F 7F 74 0F" "hand controller 2's third"
    super "$sac" "600 key 0x1d 1\n" "7F 74 7F 7F 0F" "Z on the keyboard is the third"
    super "$sac" "600 key 0x1b 1\n" "7F 78 7F 7F 0F" "X on the keyboard is the fourth"
    super "$sac" "600 pad 0 0x0080\n" "7F 7D 7F 7F 01" "Start is still the keypad's 1"
    super "" "600 pad 0 0x0004\n" "7F 7D 7F 7F 01" "without the setting X is the keypad's 1"
    super "keyboard_controller=1" "600 key 0x1d 1\n" "7F 7F 7F 7F 0F" "and Z is nothing"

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

    echo "New blank disks and data packs"
    # Menu, Disks and Data Packs (one down), a drive, New Blank Disk (three
    # down), a kind, a name. blank DRIVE KIND NAME
    blank() {
        printf '%s' "$(key $F12 100)$(downs 1 110)$(key $ENTER 130)$(downs $1 140)$(key $ENTER 230)$(downs 3 240)$(key $ENTER 300)$(downs $2 310)$(key $ENTER 370)380 type $3\n$(key $ENTER 460)480 shot last.ppm\n481 quit\n"
    }
    run blankdisk 60 "" "$(blank 1 0 "My Letters")" "$ROMS"
    run blankbig 60 "" "$(blank 1 2 "big.dsk")" "$ROMS"
    run blankpack 60 "" "$(blank 5 0 "pack")" "$ROMS"
    run blankcpm 60 "" "$(blank 1 3 "cpm")" "$ROMS"
    check_log blankdisk "disk drive 2: .*disks/My Letters.dsk \\(160 blocks\\)" "made and put in the drive"
    check_cfg blankdisk bmadam.cfg "^disk2=.*My Letters.dsk" "and kept there"
    check_log blankpack "data drive 2: .*datapacks/pack.ddp \\(256 blocks\\)" "a data pack, in data drive 2"
    if python3 - "$OUT" <<'PY'
import sys
def blocks(path, disk):
    d = open(path, "rb").read()
    order = [0, 5, 2, 7, 4, 1, 6, 3] if disk else range(8)
    return len(d) // 1024, [b"".join(d[s * 512:s * 512 + 512] for s in list(order)[b * 2:b * 2 + 2])
                            for b in range(2)], d
out = sys.argv[1]
for path, name, size, free in (("blankdisk/disks/My Letters.dsk", b"My Letters", 160, 158),
                               ("blankbig/disks/big.dsk", b"big", 720, 716),
                               ("blankpack/datapacks/pack.ddp", b"pack", 256, 253)):
    n, b, d = blocks(out + "/" + path, path.endswith("dsk"))
    v, left = b[1][:26], b[1][78:104]
    assert n == size and b[0][:3] == b"\xc3\xe7\xfc", path
    assert v[:12] == (name + b"\x03").ljust(12) and v[13:17] == b"\x55\xaa\x00\xff", path
    assert int.from_bytes(v[17:21], "little") == size, path
    assert left[:12] == b"BLOCKS LEFT\x03" and int.from_bytes(left[17:19], "little") == free, path
n, b, d = blocks(out + "/blankcpm/disks/cpm.dsk", True)
assert n == 160 and b[0][:3] == b"\xc3\xe7\xfc" and d.count(b"\xe5") == 159 * 1024
PY
    then
        pass "blank: what EOS and CP/M need is on them"
    else
        fail blank "what is on them is wrong"
    fi
    echo "keep me" > "$OUT/blankdisk/disks/My Letters.dsk"
    run blankdisk 60 "" "$(blank 1 0 "My Letters")" "$ROMS"
    if [ "$(cat "$OUT/blankdisk/disks/My Letters.dsk")" = "keep me" ]; then
        pass "blank: never over one there is"
    else
        fail blank "it wrote over a disk"
    fi

    echo "Hard drives"
    run newhard 60 "" "$(newhard)600 quit\n" "$ROMS"
    check_log newhard "hard drive 1: .*harddisks/My Drive.hdd \\(49 MB\\)" "a new one, connected"
    check_cfg newhard bmadam.cfg "^harddisk1=.*My Drive.hdd" "and kept there"
    size=$(($(wc -c < "$OUT/newhard/harddisks/My Drive.hdd")))
    if [ $size -eq 52183040 ]; then
        pass "newhard: 560 cylinders, 7 heads, 26 sectors"
    else
        fail newhard "it is $size bytes"
    fi
    run nohard 60 "" "100 quit\n" "$ROMS"
    check_nolog nohard "hard drive 1:" "none unless there is one"
    if [ -f "$MEDIA/ajmhd.dsk" ]; then
        echo "AJM Software's hard disk system"
        # Its disk starts it from the new drive. Maintenance (V), Partition
        # (shift V): 40 MB, 10 of it for EOS in 5 volumes. Then volume 0 is
        # initialised (II), the system is installed (IV), and the ADAM started
        # again: now it comes from the hard drive.
        cp "$MEDIA/ajmhd.dsk" "$OUT/ajmhd.dsk"
        F2=0x3b F4=0x3d F5=0x3e SHIFT=0xe1
        rm -rf "$OUT/ajm"
        run ajm 60 "disk1=../ajmhd.dsk" "$(newhard)2300 text\n$(key $F5 2310)2600 key $SHIFT 1\n$(key $F5 2605)2612 key $SHIFT 0\n$(key 0x1f 2900)$(key $ENTER 2950)3150 text\n$(key 0x1c 3200)3500 type 10\n$(key $ENTER 3560)$(key 0x22 3800)$(key $ENTER 3850)$(key 0x1f 4100)$(key $ENTER 4150)4400 text\n$(key 0x1c 4410)$(key $F2 5300)$(key $ENTER 5600)$(key 0x1c 5700)$(key $ESC 6300)$(key $F4 6600)7800 text\n7801 quit\n" "$ROMS"
        check_text ajm "Partition|Maintenance Functions" "it starts from its disk with a new drive"
        check_text ajm "Cyls. +=   560" "the drive is 40 MB to it too"
        check_text ajm "Drive D:  8192 kbytes" "divided"
        mv "$OUT/ajm/harddisks/My Drive.hdd" "$OUT/ajm/harddisks/ajm.hdd"
        run ajm 60 "disk1=../ajmhd.dsk harddisk1=./harddisks/ajm.hdd" "2400 text\n2401 quit\n" "$ROMS"
        check_text ajm "NAME:   HD 1, Vol 0" "installed, and started from the hard drive"
        if cmp -s "$MEDIA/ajmhd.dsk" "$OUT/ajmhd.dsk"; then
            pass "ajm: its disk is as it was"
        else
            fail ajm "its disk was changed"
        fi
        if [ -f "$MEDIA/tdoside.dsk" ]; then
            # TDOS's installer writes the system to the hard drive and a disk that
            # starts it (3, disk drive 1; RAM disk after the drives; 7, 1418K, for
            # each disk drive; no changes to the rest). Then a file is copied to the hard drive.
            mv "$OUT/ajm/harddisks/ajm.hdd" "$OUT/ajm/ajm.hdd"
            cp "$MEDIA/tdoside.dsk" "$OUT/tdoside.dsk"
            line() { printf '%s' "$1 type $2\\n$(key $ENTER $(($1 + 90)))"; }
            run ajm 60 "disk1=../tdoside.dsk harddisk1=./ajm.hdd" "$(line 900 40itd45n)$(line 2600 3)$(line 3300 a)$(key $ENTER 4050)$(line 4700 7)$(line 5400 7)$(line 6100 7)$(line 6800 7)$(line 7500 0)$(line 8200 0)$(line 8900 0)$(line 9600 n)$(line 10300 n)$(line 11000 n)$(line 11700 n)$(line 12400 n)$(key $ENTER 13100)13900 text\n13901 quit\n" "$ROMS"
            check_text ajm "System Written Successfully" "TDOS installs itself on the hard drive"
            run ajm 60 "disk1=../tdoside.dsk harddisk1=./ajm.hdd" "$(line 1500 "dir a:")2200 text\n2210 type copy e:nswp.com d:\n$(key $ENTER 2500)7000 text\n7001 quit\n" "$ROMS"
            check_text ajm "with MI Serial Ports" "and starts"
            check_text ajm "A0: 8160k Used:    0k" "with empty 8 MB drives"
            run ajm 60 "disk1=../tdoside.dsk harddisk1=./ajm.hdd" "$(line 1500 "dir d:")2200 text\n2201 quit\n" "$ROMS"
            check_text ajm "NSWP    .COM  12k" "which keep a file"
        fi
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
    echo "The state in a snapshot (snapshot_test.c)"
    # A machine that goes on from its snapshot must do just what the first one
    # did, to the last bit: for programs that use each part of it.
    SNAP="$OUT/snapstate"
    mkdir -p "$SNAP"
    rom() {
        local f
        for f in "$@"; do [ -f "$ROMS/$f" ] && break; done
        printf '%s' "$ROMS/$f"
    }
    head -c 8192 "$(rom EOS.ROM "eos 6 rev 57 08dd.u22")" > "$SNAP/eos.rom"
    al2="$(rom al2.bin sp0256-al2.bin)"
    [ -f "$al2" ] || al2=-
    # snapstate NAME ARGS: its disk or hard drive is a copy, for it to write to
    snapstate() {
        local name=$1
        shift
        (cd "$SNAP" && "$HERE/build/snapshot_test" "$(rom OS7.ROM COLECO.ROM os7.u2)" eos.rom \
            "$(rom WRITER.ROM wp_r80.rom)" "$al2" "$name" "$@" > "$name.txt" 2>&1)
        if grep -q "runtime error\|AddressSanitizer" "$SNAP/$name.txt" ||
            ! grep "^PASS" "$SNAP/$name.txt"; then
            fail snapstate "$name (see out/snapstate/$name.txt)"
        fi
    }
    snapstate smartwriter "type=Hello there"
    snapstate no-cartridge cv frames=300
    snapstate f18a f18a "type=Hello there"
    [ -f "$MEDIA/dk.bin" ] && snapstate donkey-kong cv "cart=$MEDIA/dk.bin"
    [ -f "$MEDIA/turbo.rom" ] && snapstate turbo cv "cart=$MEDIA/turbo.rom" spin frames=900
    python3 "$HERE/make_supercart.py" "$SNAP/super.rom"
    snapstate super-game-cartridge cv cart=super.rom frames=90 more=90
    [ -f "$MEDIA/megacart.rom" ] && snapstate megacart cv "cart=$MEDIA/megacart.rom" frames=900
    if [ -f "$MEDIA/cpm.dsk" ]; then
        cp "$MEDIA/cpm.dsk" "$SNAP/cpm.dsk"
        snapstate cpm-2mb disk=cpm.dsk k=2048 frames=900 "type=dir~stat~"
    fi
    if [ -f "$MEDIA/ajmhd.dsk" ]; then
        cp "$MEDIA/ajmhd.dsk" "$SNAP/ajmhd.dsk"
        python3 -c "open('$SNAP/hard.hdd', 'wb').truncate(20 * 1024 * 1024)"
        snapstate hard-drive disk=ajmhd.dsk hard=hard.hdd frames=20 more=900
    fi
    if [ -f "$MEDIA/tdos80.dsk" ]; then
        cp "$MEDIA/tdos80.dsk" "$SNAP/tdos80.dsk"
        snapstate tdos-80-columns disk=tdos80.dsk orphanware frames=1500 "type=dir~"
    fi
    if [ -f "$MEDIA/cpm.dsk" ]; then
        echo "Snapshots"
        # CP/M shows its disk's directory, Ctrl+F12 saves a snapshot, and STAT
        # changes the screen. The menu (Snapshots is seven down) goes back.
        mkdir -p "$OUT/snap/disks"
        cp "$MEDIA/cpm.dsk" "$OUT/snap/disks/cpm.dsk"
        CTRL=0xe0
        run snap 60 "disk1=./disks/cpm.dsk" "900 type dir\\\\n\n1200 text\n1210 key $CTRL 1\n$(key $F12 1215)1220 key $CTRL 0\n1300 type stat\\\\n\n1700 text\n$(key $F12 1710)$(downs 7 1720)$(key $ENTER 1760)1765 shot menu.ppm\n$(key $DOWN 1770)$(key $ENTER 1780)1900 text\n1910 type era zz\\\\n\n2200 text\n2201 quit\n" "$ROMS"
        check_log snap "Snapshot saved: .*/snapshots/000001-cpm\.snap" "Ctrl+F12 saves one"
        check_log snap "went back to a snapshot" "Restore the Latest"
        screens() { python3 - "$OUT/$1/log.txt" <<'PY'
import re, sys
s = re.findall(r'screen:\n(.*?)end of screen', open(sys.argv[1], errors='replace').read(), re.S)
print(int(len(s) == 4 and s[0] == s[2] != s[1] and s[3] != s[2] and 'ERA ZZ' in s[3].upper()))
PY
        }
        if [ "$(screens snap)" = 1 ]; then
            pass "snap: the screen is as it was, and CP/M goes on from there"
        else
            fail snap "not where it was (see the screens in out/snap/log.txt)"
        fi
        # On a card with another machine: it becomes the snapshot's.
        mkdir -p "$OUT/snapother"
        cp -R "$OUT/snap/disks" "$OUT/snap/snapshots" "$OUT/snapother/"
        # A ColecoVision's menu has no disks and no game reset to choose.
        RESTORE="$(key $F12 100)$(downs 5 110)$(key $ENTER 140)$(key $DOWN 150)$(key $ENTER 160)"
        run snapother 60 "colecovision=1 video_chip=f18a" "${RESTORE}300 text\n301 quit\n" "$ROMS"
        check_text snapother "A0>" "a ColecoVision becomes the ADAM it was"
        check_cfg snapother bmadam.cfg "^disk1=./disks/cpm.dsk" "with its disk"
        check_cfg snapother bmadam.cfg "^video_chip=tms9928a" "and its settings, kept in bmadam.cfg"
        # One of 0.7.0's or 0.8.0's, whose machine had no modem, nor a Super Game Cartridge.
        mkdir -p "$OUT/snapold"
        cp -R "$OUT/snap/disks" "$OUT/snap/snapshots" "$OUT/snapold/"
        python3 - "$OUT/snapold/snapshots/000001-cpm.snap" <<'PY'
import struct, sys, zlib
b = open(sys.argv[1], 'rb').read()
state = zlib.decompress(b[20:])[:-29]
# Nor an expansion ROM: the last setting, and the last check sum.
at = 4
for i in range(struct.unpack_from('<I', state)[0] - 1):
    at += 2 + struct.unpack_from('<H', state, at)[0]
end = at + 2 + struct.unpack_from('<H', state, at)[0]
state = struct.pack('<I', 16) + state[4:at] + state[end:end + 40] + state[end + 44:]
open(sys.argv[1], 'wb').write(b[:8] + struct.pack('<III', 1, len(state), zlib.crc32(state)) + zlib.compress(state))
PY
        run snapold 60 "colecovision=1 video_chip=f18a" "${RESTORE}300 text\n301 quit\n" "$ROMS"
        check_text snapold "A0>" "a snapshot from before the modem"
        # What can't be gone back to leaves the machine alone.
        for bad in changed nodisk damaged; do
            mkdir -p "$OUT/snap$bad"
            cp -R "$OUT/snap/disks" "$OUT/snap/snapshots" "$OUT/snap$bad/"
        done
        python3 - "$OUT" <<'PY'
import sys
def poke(path, at):
    b = bytearray(open(path, 'rb').read())
    b[at] ^= 0x55
    open(path, 'wb').write(b)
poke(sys.argv[1] + '/snapchanged/disks/cpm.dsk', 100000)
poke(sys.argv[1] + '/snapdamaged/snapshots/000001-cpm.snap', 5000)
PY
        rm "$OUT/snapnodisk/disks/cpm.dsk"
        run snapchanged 60 "colecovision=1" "${RESTORE}200 shot ask.ppm\n201 quit\n" "$ROMS"
        check_log snapchanged "cpm.dsk has changed since" "asks when the disk isn't as it was"
        check_nolog snapchanged "went back" "and waits for the answer"
        run snapnodisk 60 "colecovision=1" "${RESTORE}200 quit\n" "$ROMS"
        check_log snapnodisk "Its disk isn't there: ./disks/cpm.dsk" "says when the disk is gone"
        check_nolog snapnodisk "went back" "and changes nothing"
        run snapdamaged 60 "colecovision=1" "${RESTORE}200 quit\n" "$ROMS"
        check_log snapdamaged "The file is damaged" "a damaged file is refused"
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
    if [ -f "$MEDIA/tdos80.dsk" ]; then
        # A disk made with TDOS's 80OBS45, with the SmartKeys on line 25.
        echo "TDOS in 80 columns"
        mkdir -p "$OUT/tdos80"
        cp "$MEDIA/tdos80.dsk" "$OUT/tdos80/tdos80.dsk"
        run tdos80 60 "disk1=tdos80.dsk columns80=orphanware" "1200 type dir\\\\n\n1900 text\n1901 quit\n" "$ROMS"
        check_text tdos80 "^[^ ]+ *\\.COM +[0-9]+k : .* : .* : " "DIR's four columns"
        check_text tdos80 "I  COPY +II REN +III DEL" "the SmartKeys on line 25"
    fi
    echo "A Super Game Cartridge (make_supercart.py)"
    # It counts its starts in its own flash chip: a second by a reset, a third
    # after the Pi was switched off and on, when it has another name.
    for m in cv adam; do
        mkdir -p "$OUT/super-$m/cartridges"
        python3 "$HERE/make_supercart.py" "$OUT/super-$m/cartridges/super.rom"
        cp "$OUT/super-$m/cartridges/super.rom" "$OUT/super-$m/before.rom"
        cv=0 again="$(key $F12 400)$(downs 3 410)$(key $ENTER 440)"
        [ $m = cv ] && cv=1 again="$(key $F12 400)$(downs 1 410)$(key $ENTER 440)"
        run super-$m 60 "colecovision=$cv" "100 run ./cartridges/super.rom\n350 text\n${again}800 text\n801 quit\n" "$ROMS"
        check_log super-$m "128K, Super Game Cartridge\\)" "known from a MegaCart ($m)"
        check_text super-$m "^BANKS OK" "every bank is where it should be"
        check_nolog super-$m "^BANKS WRONG" "nor is any after a reset"
        check_text super-$m "^START 1" "it writes to its chip"
        check_text super-$m "^START 2" "and starts again after a reset"
        mv "$OUT/super-$m/cartridges/super.rom" "$OUT/super-$m/cartridges/renamed.rom"
        cp "$OUT/super-$m/log.txt" "$OUT/super-$m/first.txt"
        run super-$m 60 "colecovision=$cv cartridge=" "100 run ./cartridges/renamed.rom\n350 text\n351 quit\n" "$ROMS"
        check_text super-$m "^START 3" "what it saved is there the next time"
        check_nolog super-$m "^BANKS WRONG" "with every bank in its place"
        if cmp -s "$OUT/super-$m/before.rom" "$OUT/super-$m/cartridges/renamed.rom"; then
            pass "super-$m: the cartridge's own file is as it was"
        else
            fail super-$m "the cartridge's own file was changed"
        fi
    done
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
