#!/bin/bash
#
# Runs the emulator port on the PC (see host_sim.c) through a set of
# scripted tests and checks the results.
#
#   tools/hostsim/run_tests.sh
#   BMAMIGA_ROMS=/path/to/roms BMAMIGA_WORKBENCH=/path/to/workbench13.adf \
#       tools/hostsim/run_tests.sh
#   tools/hostsim/run_tests.sh --part 1     (to 3: a third of them, so that
#                                           all can run at the same time)
#
# Kickstart ROMs can't be shipped, so the tests start the Amiga with AROS,
# the free replacement Kickstart that Amiberry comes with. With
# BMAMIGA_ROMS set to a folder holding a Kickstart 1.3 ROM (kick13.rom, or
# Amiga Forever's amiga-os-130.rom with its rom.key) and BMAMIGA_WORKBENCH
# to a Workbench 1.3 disk, Workbench is booted, typed at and clicked on
# too. Output, including screenshots (.ppm), goes to tools/hostsim/out/.
#

set -u

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
OUT=$HERE/out
SIM=$HERE/build/bmamiga_sim

# Build first (make -C tools/hostsim) when running parts at once.
PART=all
if [ "${1:-}" = "--part" ]; then
    PART=$2
    OUT=$OUT/part$PART
fi

make -s -C "$HERE" -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)" || exit 1

# The network's sockets (src/port/bmnet.c) first: they need no Amiga.
make -s -C "$HERE" "$HERE/build/bmnet_test" || exit 1
if ! "$HERE/build/bmnet_test"; then
    echo "bmnet's tests failed." >&2
    exit 1
fi
make -s -C "$HERE" "$HERE/build/threads_test" || exit 1
if ! "$HERE/build/threads_test"; then
    echo "The threads' tests failed." >&2
    exit 1
fi

rm -rf "$OUT"
mkdir -p "$OUT/aros"
cp "$ROOT"/third_party/amiberry/roms/aros-*.bin "$OUT/aros/"

FAILED=0
pass() { echo "PASS  $1"; }
fail() { echo "FAIL  $1: $2"; FAILED=$((FAILED + 1)); }

# run NAME REFRESH ROMS CMDLINE SCRIPT: runs the simulator in out/NAME, a
# stand-in SD card with ROMS as its roms folder (and a disks folder), for
# at most 5 minutes.
run() {
    local name=$1 refresh=$2 roms=$3 cmdline=$4 script=$5
    mkdir -p "$OUT/$name/disks"
    [ -e "$OUT/$name/roms" ] || ln -s "$roms" "$OUT/$name/roms"
    (cd "$OUT/$name" && printf "$script" | BMAMIGA_REFRESH=$refresh \
        BMAMIGA_CMDLINE="root=. $cmdline" perl -e 'alarm 300; exec @ARGV' "$SIM" > log.txt 2>&1)
}

# check_log NAME REGEX MESSAGE: the log must contain REGEX
check_log() {
    if grep -Eq "$2" "$OUT/$1/log.txt"; then
        pass "$1: $3"
    else
        fail "$1" "$3 (see out/$1/log.txt)"
    fi
}

# check_cfg NAME LINE MESSAGE: bmamiga.cfg must have LINE (a regex)
check_cfg() {
    if grep -Eq "$2" "$OUT/$1/bmamiga.cfg" 2>/dev/null; then
        pass "$1: $3"
    else
        fail "$1" "$3 (bmamiga.cfg: $(tr '\n' ' ' < "$OUT/$1/bmamiga.cfg" 2>/dev/null))"
    fi
}

# check_frames NAME: no audio underruns once started (frame 300), and every
# frame presented
check_frames() {
    local log=$OUT/$1/log.txt line frame presented late
    late=$(grep "audio underrun" "$log" | sed 's/.*frame \([0-9]*\):.*/\1/' | awk '$1 > 300' | wc -l)
    if [ "$late" -eq 0 ]; then
        pass "$1: no audio underruns once started"
    else
        fail "$1" "$late audio underruns after frame 300 (see out/$1/log.txt)"
    fi
    line=$(grep "frames presented" "$log" | tail -1)
    frame=$(echo "$line" | sed 's/.*frame \([0-9]*\):.*/\1/')
    presented=$(echo "$line" | sed 's/.*: \([0-9]*\) frames presented/\1/')
    if [ -n "$frame" ] && [ "${presented:-0}" -ge "$frame" ]; then
        pass "$1: no dropped frames ($presented/$frame)"
    else
        fail "$1" "frames presented: $line"
    fi
}

# PPM helpers: python3 ppm.py FILE ...
cat > "$OUT/ppm.py" <<'EOF'
import sys
def load(path):
    data = open(path, 'rb').read()
    fields, pos = [], 0
    while len(fields) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[pos:end])
        pos = end
    return int(fields[1]), int(fields[2]), data[pos + 1:]
cmd = sys.argv[1]
if cmd == 'colour':            # FILE R G B: has a pixel of that colour
    w, h, px = load(sys.argv[2])
    want = bytes(int(v) for v in sys.argv[3:6])
    sys.exit(0 if any(px[i:i + 3] == want for i in range(0, len(px), 3)) else 1)
elif cmd == 'colours':         # FILE N: has at least N colours
    w, h, px = load(sys.argv[2])
    seen = {px[i:i + 3] for i in range(0, len(px), 3)}
    sys.exit(0 if len(seen) >= int(sys.argv[3]) else 1)
elif cmd == 'size':            # FILE W H
    w, h, px = load(sys.argv[2])
    sys.exit(0 if (w, h) == (int(sys.argv[3]), int(sys.argv[4])) else 1)
elif cmd == 'pointer':         # FILE: where the (red) mouse pointer is
    w, h, px = load(sys.argv[2])
    pts = [(i % w, i // w) for i in range(w * h)
           if px[3 * i] > 200 and px[3 * i + 1] < 90 and px[3 * i + 2] < 90]
    print('%d %d' % (min(p[0] for p in pts), min(p[1] for p in pts)) if pts else 'none')
elif cmd == 'differ':          # A B: the pictures differ
    sys.exit(0 if load(sys.argv[2])[2] != load(sys.argv[3])[2] else 1)
elif cmd == 'differ_above':    # A B ROWS: the pictures' first ROWS lines differ
    wa, ha, pa = load(sys.argv[2])
    wb, hb, pb = load(sys.argv[3])
    n = 3 * wa * int(sys.argv[4])
    sys.exit(0 if (wa, ha) != (wb, hb) or pa[:n] != pb[:n] else 1)
EOF
ppm() { python3 "$OUT/ppm.py" "$@"; }

if [ $PART = all ] || [ $PART = 1 ]; then
echo "AROS, with no Kickstart, on a 50 Hz display"
run aros 50 "$OUT/aros" "" '1000 shot boot.ppm\n1000 audio\n1001 quit\n'
check_log aros "machine 50\.[0-9]+ Hz, synchronised to the display" "a PAL Amiga locked to 50 Hz"
check_log aros "Amiga 500" "an Amiga 500 (the default model)"
check_frames aros
if ppm size "$OUT/aros/boot.ppm" 752 576 && ppm colours "$OUT/aros/boot.ppm" 8; then
    pass "aros: AROS's boot screen, 752x576"
else
    fail aros "no AROS boot screen (see out/aros/boot.ppm)"
fi
if grep -q "migration" "$OUT/aros/log.txt"; then
    fail aros "imported a desktop Amiberry's settings"
else
    pass "aros: no desktop Amiberry settings imported"
fi

echo "On a 60 Hz display"
run timer 60 "$OUT/aros" "" '1900 quit\n'
check_log timer "display 60\.00 Hz, machine 50\.[0-9]+ Hz, timer paced" "a PAL Amiga timer paced on 60 Hz"
# Amiberry's own waits, pacing itself, don't count as the Pi's work.
check_log timer "load [0-9]+% .*, 0 of [0-9]+ frames late" "its pacing isn't counted as load"

echo "The Pi's power and heat"
# The firmware's flags: 1 low voltage, 2 capped, 4 throttled, 8 warm; from
# 10000 on the same since power-on.
BMAMIGA_SIM_ARM="1500 50005" run lowvolt 50 "$OUT/aros" "" '700 quit\n'
check_log lowvolt "slowed down now: low voltage, throttled; since power-on: low voltage, throttled" "low voltage is in the log"
if [ "$(grep -c 'warning: ' "$OUT/lowvolt/log.txt")" = 1 ]; then
    pass "lowvolt: one warning on the screen"
else
    fail lowvolt "not one warning (see out/lowvolt/log.txt)"
fi
check_log lowvolt "warning: Low voltage" "of the low voltage"
BMAMIGA_SIM_ARM="2400 50000" run oldvolt 50 "$OUT/aros" "" '700 quit\n'
check_log oldvolt "slowed down now: no; since power-on: low voltage, throttled" "low voltage before the start is in the log"
if grep -q "warning: " "$OUT/oldvolt/log.txt"; then
    fail oldvolt "warned of what was over (see out/oldvolt/log.txt)"
else
    pass "oldvolt: no warning of what was over"
fi
BMAMIGA_SIM_ARM="2400 0 10000" run dip 50 "$OUT/aros" "" '700 quit\n'
check_log dip "warning: Low voltage" "a short dip between two looks is warned of"
BMAMIGA_SIM_ARM="2000 80008" run hot 50 "$OUT/aros" "" '700 quit\n'
check_log hot "warning: The Pi is hot" "heat is warned of"

echo "Menu"
# F12 opens it: the selection bar is orange (Workbench's).
run menu 50 "$OUT/aros" "" '200 key 0x45 1\n201 key 0x45 0\n230 shot menu.ppm\n240 key 0x29 1\n241 key 0x29 0\n280 shot closed.ppm\n281 quit\n'
if ppm size "$OUT/menu/menu.ppm" 640 480 && ppm colour "$OUT/menu/menu.ppm" 255 137 0; then
    pass "menu: F12 opens the menu"
else
    fail menu "no menu (see out/menu/menu.ppm)"
fi
if ppm size "$OUT/menu/closed.ppm" 752 576; then
    pass "menu: Esc closes it, back to the Amiga"
else
    fail menu "the menu didn't close (see out/menu/closed.ppm)"
fi

echo "Floppy disks"
# Menu, Floppy Drives, DF0:, the disk (the browser starts in disks): kept
# in bmamiga.cfg, and put in DF0: at the next boot.
mkdir -p "$OUT/floppy/disks"
head -c 901120 /dev/zero > "$OUT/floppy/disks/blank.adf"
run floppy 50 "$OUT/aros" "" '200 key 0x45 1\n201 key 0x45 0\n220 key 0x28 1\n221 key 0x28 0\n240 key 0x28 1\n241 key 0x28 0\n260 key 0x28 1\n261 key 0x28 0\n300 quit\n'
check_cfg floppy "^df0=.*disks/blank\.adf" "the disk is kept in bmamiga.cfg"
(cd "$OUT/floppy" && printf '100 quit\n' | BMAMIGA_REFRESH=50 BMAMIGA_CMDLINE="root=." \
    perl -e 'alarm 300; exec @ARGV' "$SIM" > log2.txt 2>&1)
if grep -q "DF0: .*blank.adf" "$OUT/floppy/log2.txt"; then
    pass "floppy: back in DF0: at the next boot"
else
    fail floppy "not in DF0: at the next boot (see out/floppy/log2.txt)"
fi

echo "Model"
# Menu, down to Model (past Floppy Drives and Hard Drives and CD), Enter,
# down two (Amiga 500+): kept for the next boot, which then starts that
# model.
run model 50 "$OUT/aros" "" '200 key 0x45 1\n201 key 0x45 0\n220 key 0x51 1\n221 key 0x51 0\n230 key 0x51 1\n231 key 0x51 0\n240 key 0x28 1\n241 key 0x28 0\n260 key 0x51 1\n261 key 0x51 0\n270 key 0x51 1\n271 key 0x51 0\n280 key 0x28 1\n281 key 0x28 0\n300 quit\n'
check_cfg model "^model=A500\+" "Amiga 500+ kept in bmamiga.cfg"
(cd "$OUT/model" && printf '100 quit\n' | BMAMIGA_REFRESH=50 BMAMIGA_CMDLINE="root=." \
    perl -e 'alarm 300; exec @ARGV' "$SIM" > log2.txt 2>&1)
if grep -q "BMAmiga: Amiga 500+" "$OUT/model/log2.txt"; then
    pass "model: the next boot is an Amiga 500+"
else
    fail model "the next boot isn't an Amiga 500+ (see out/model/log2.txt)"
fi

echo "Sound rate"
# The Pi's HDMI plays 48 kHz: the core makes its sound at that rate
# (made at 44.1 kHz, the batches were stretched to fill the gap: throbbing).
BMAMIGA_SIM_RATE=48000 run rate48 50 "$OUT/aros" "" '300 quit\n'
check_log rate48 "sound 48000 Hz" "the core's sound at the output's 48 kHz"
check_log rate48 "FREQ=48000" "Amiberry makes it at 48 kHz"

echo "CPU timing"
# CPU Speed: Compatible by default (an A500's 68000 not cycle-exact, after
# the setup's hard reset), Cycle-exact when asked for.
mkdir -p "$OUT/cpucompat" "$OUT/cpuexact"
printf 'model=A500\n' > "$OUT/cpucompat/bmamiga.cfg"
printf 'model=A500\ncpu_speed=exact\n' > "$OUT/cpuexact/bmamiga.cfg"
run cpucompat 50 "$OUT/aros" "" '200 quit\n'
run cpuexact 50 "$OUT/aros" "" '200 quit\n'
if grep -a "CPU=68000" "$OUT/cpucompat/log.txt" | tail -1 | grep -q "cycle-exact"; then
    fail cpucompat "the default is still cycle-exact (see out/cpucompat/log.txt)"
else
    pass "cpucompat: an A500's CPU not cycle-exact by default"
fi
if grep -a "CPU=68000" "$OUT/cpuexact/log.txt" | tail -1 | grep -q "cycle-exact"; then
    pass "cpuexact: Cycle-exact when asked for"
else
    fail cpuexact "Cycle-exact asked for, not given (see out/cpuexact/log.txt)"
fi

echo "Warp"
run warp 50 "$OUT/aros" "" '200 key 0x44 1\n201 key 0x44 0\n400 shot warp.ppm\n401 key 0x44 1\n402 key 0x44 0\n600 quit\n'
check_log warp "BMAmiga: warp on" "F11 turns warp on"
check_log warp "BMAmiga: warp off" "and off again"

echo "Gamepad"
# The first gamepad's fire button reaches the core as its player 1 (p1),
# whose joystick is the one in the Amiga's port 2.
run gamepad 50 "$OUT/aros" "" '200 pad 0 1\n210 pad 0 0\n300 quit\n'
check_log gamepad "input p1 b down" "fire reaches the joystick in port 2"
# A pad with an analog stick at rest (its position runs 0 to 65535, the
# centre 32767) holds no direction; its D-pad's down still reaches the
# joystick, once (frames 260 to 270).
run stick 50 "$OUT/aros" "" '200 axis 0 32767 32767\n201 pad 0 0\n260 pad 0 0x2000\n270 pad 0 0\n300 quit\n'
if [ "$(grep -c 'input p1 dpad_down down' "$OUT/stick/log.txt")" = 1 ] && \
   ! grep -q 'input p1 dpad_right down' "$OUT/stick/log.txt"; then
    pass "stick: a stick at rest holds no direction, the D-pad still works"
else
    fail stick "a stick at rest holds a direction (see out/stick/log.txt)"
fi

fi

if [ $PART = all ] || [ $PART = 2 ]; then
echo "Hard drives and CD"
# A folder as DH0: and an ISO in the CD drive (uaescsi.device, which
# Amiberry's file system mounts as CD0:), kept in bmamiga.cfg: mounted by
# the hard reset BMAmiga makes as the Amiga starts.
mkdir -p "$OUT/drives/disks/work" "$OUT/drives/cd"
echo "hello from the card" > "$OUT/drives/disks/work/hello.txt"
echo "hello from the cd" > "$OUT/drives/cd/readme.txt"
hdiutil makehybrid -quiet -iso -joliet -default-volume-name BMTEST \
    -o "$OUT/drives/disks/test.iso" "$OUT/drives/cd"
printf 'dh0=disks/work\ncd0=disks/test.iso\n' > "$OUT/drives/bmamiga.cfg"
run drives 50 "$OUT/aros" "model=A1200" '600 quit\n'
check_log drives "BMAmiga: DH0: disks/work" "DH0: from bmamiga.cfg"
check_log drives "Z2 0x00e90000 .*Filesystem autoconfig" "Amiberry's file system board, for the folder and CD0:"
check_log drives "uaescsi.device:0 = IMAGE:.*test\.iso" "the ISO in uaescsi.device's unit 0"

echo "Amiga Setup"
# A 68020 with 2M of chip RAM from bmamiga.cfg, and 4M of fast RAM from
# bmamiga.uae (with a comment), all from the hard reset as the Amiga starts;
# the fourth setting is CPU Speed's default, Compatible (cycle_exact=false).
mkdir -p "$OUT/setup"
printf 'cpu=68020\nchip_ram=2048\n' > "$OUT/setup/bmamiga.cfg"
printf '# more of Amiberry\x27s settings\nfastmem_size=4\n' > "$OUT/setup/bmamiga.uae"
run setup 50 "$OUT/aros" "" '400 quit\n'
check_log setup "Amiga setup: 5 setting" "bmamiga.cfg's and bmamiga.uae's settings taken"
check_log setup "CPU=68020" "the 68020 from the CPU setting"
check_log setup "2048K/[0-9]+ = +2048K .*Chip memory" "2M of chip RAM"
check_log setup "Fast memory" "fast RAM from bmamiga.uae"
# The menu: down to Amiga Setup (past Floppy Drives, Hard Drives and CD,
# Model), Enter, down to Sound Filter (past Kickstart and nine more), Enter,
# down to Off, Enter.
script='200 key 0x45 1\n201 key 0x45 0\n'
f=220
for i in 1 2 3; do script="$script$f key 0x51 1\n$((f + 1)) key 0x51 0\n"; f=$((f + 10)); done
script="$script$f key 0x28 1\n$((f + 1)) key 0x28 0\n"; f=$((f + 20))
for i in 1 2 3 4 5 6 7 8 9 10; do script="$script$f key 0x51 1\n$((f + 1)) key 0x51 0\n"; f=$((f + 10)); done
script="$script$f key 0x28 1\n$((f + 1)) key 0x28 0\n"; f=$((f + 20))
script="$script$f key 0x51 1\n$((f + 1)) key 0x51 0\n"; f=$((f + 10))
script="$script$f key 0x28 1\n$((f + 1)) key 0x28 0\n$((f + 30)) quit\n"
run setupmenu 50 "$OUT/aros" "" "$script"
check_cfg setupmenu "^sound_filter=off" "Sound Filter Off kept in bmamiga.cfg"
check_log setupmenu "Amiga setup: 3 setting" "and given to Amiberry at once"

echo "A CD32's disc with the Amiga Setup"
# The setup's hard reset as the Amiga starts empties a CD32's own drive; the
# disc must go back in after it (0.2.0's Pi 5 started without its disc).
mkdir -p "$OUT/cd32/disks"
cp "$OUT/drives/disks/test.iso" "$OUT/cd32/disks/"
printf 'model=CD32\namiga_network=bsdsocket\ncd0=disks/test.iso\n' > "$OUT/cd32/bmamiga.cfg"
run cd32 50 "$OUT/aros" "" '300 quit\n'
check_log cd32 "hardreset" "the setup's hard reset"
check_log cd32 "CD32: media changed = 1" "the disc in the CD32's drive after it"
# Amiberry puts bsdsocket.library in the UAE Boot ROM only as it starts, so
# the setup's network must be on its command line (0.2.4's Amiga had no
# TCP stack).
check_log cd32 "start with bsdsocket_emu=true" "the setup's network given to Amiberry's start"
check_log cd32 "bsdsocket.library installed" "bsdsocket.library in the UAE Boot ROM"

echo "Zorro III RAM and an RTG card"
# Amiga Setup's Zorro III RAM and RTG card: both above 16 MB, so the CPU
# addresses 32 bits; from the setup's hard reset.
mkdir -p "$OUT/z3rtg"
printf 'model=A1200\ncpu=68020\nz3_ram=64\nrtg=16\n' > "$OUT/z3rtg/bmamiga.cfg"
run z3rtg 50 "$OUT/aros" "" '400 quit\n'
check_log z3rtg "Z3 0x[0-9A-F]+ +64M RAM" "64 MB of Zorro III RAM"
check_log z3rtg "16M.*RTG RAM|RTG RAM.*16M|Z3 0x[0-9A-F]+ +16M IO +RTG" "a 16 MB RTG card"
if grep -a "CPU=68020" "$OUT/z3rtg/log.txt" | tail -1 | grep -q "24-bit"; then
    fail z3rtg "still 24-bit addressing after the setup's hard reset (see out/z3rtg/log.txt)"
else
    pass "z3rtg: 32-bit addressing after the setup's hard reset"
fi

echo "JIT"
# Amiga Setup's JIT on an A1200 with a 68020: Amiberry's JIT, indirect, with
# its 16 MB cache, from the setup's hard reset; the same picture as without.
mkdir -p "$OUT/jit" "$OUT/nojit"
printf 'model=A1200\ncpu=68020\njit=on\n' > "$OUT/jit/bmamiga.cfg"
printf 'model=A1200\ncpu=68020\ncpu_speed=max\n' > "$OUT/nojit/bmamiga.cfg"
run jit 50 "$OUT/aros" "" '600 shot screen.ppm\n601 quit\n'
run nojit 50 "$OUT/aros" "" '600 shot screen.ppm\n601 quit\n'
check_log jit "CPU=68020.*JIT=.*16384" "the JIT, with its 16 MB cache"
check_log jit "translation cache size : 16384 KB" "its code cache made"
# AROS's "Waiting for bootable media" line (from line 330) blinks, so only
# the eyes and the logo above it are compared.
if ! ppm differ_above "$OUT/jit/screen.ppm" "$OUT/nojit/screen.ppm" 320; then
    pass "jit: the same picture as without it"
else
    fail jit "the picture differs from the one without the JIT (see out/jit/screen.ppm)"
fi
# The JIT with Zorro III RAM and an RTG card: Zorro III at 0x10000000
# (Amiberry's UAE mapping), as the JIT needs every Amiga address below 2 GB
# on the Pi; at 0x40000000 it crashed compiling code there.
mkdir -p "$OUT/jitz3"
printf 'model=A1200\ncpu=68020\njit=on\nz3_ram=64\nrtg=16\n' > "$OUT/jitz3/bmamiga.cfg"
run jitz3 50 "$OUT/aros" "" '300 quit\n'
check_log jitz3 "Z3 0x10000000 0x10000000 +64M RAM" "Zorro III RAM at 0x10000000 with the JIT"

echo "The card's second partition"
# BMAMIGA_SD2 stands for SD2: (the card's second partition, an exFAT one for
# big disk images): F12, Hard Drives and CD, DH0:, Hard Disk Image..., up
# from the disks folder to the card's top, SD2:, hd, big.hdf. Its path (long
# here) is kept whole in bmamiga.cfg.
mkdir -p "$OUT/sd2/disks" "$OUT/sd2/second/hd"
dd if=/dev/zero of="$OUT/sd2/second/hd/big.hdf" bs=1024 count=4096 2> /dev/null
f=200
script="$f key 0x45 1\n$((f + 1)) key 0x45 0\n"; f=$((f + 20))
for key in 0x51 0x28 0x28 0x28 0x52 0x28 0x52 0x28 0x28 0x28 0x28; do
    script="$script$f key $key 1\n$((f + 1)) key $key 0\n"; f=$((f + 15))
done
script="$script$((f + 60)) quit\n"
mkdir -p "$OUT/sd2"
[ -e "$OUT/sd2/roms" ] || ln -s "$OUT/aros" "$OUT/sd2/roms"
(cd "$OUT/sd2" && printf "$script" | BMAMIGA_SD2="$OUT/sd2/second" BMAMIGA_REFRESH=50 \
    BMAMIGA_CMDLINE="root=." perl -e 'alarm 300; exec @ARGV' "$SIM" > log.txt 2>&1)
check_cfg sd2 "^dh0=$OUT/sd2/second/hd/big\.hdf\$" "a disk image chosen on SD2:, its long path kept whole"
check_log sd2 "Drive DH0: .*second/hd/big\.hdf" "and mounted as DH0:"

echo "USB sticks"
# BMAMIGA_USB stands for a USB stick (USB:): the same keys as for SD2: above
# reach it, listed at the card's top where SD2: was. Pulled out once the
# menu is closed, it says a hard drive was on it.
mkdir -p "$OUT/usbhd/disks" "$OUT/usbhd/stick/hd"
dd if=/dev/zero of="$OUT/usbhd/stick/hd/big.hdf" bs=1024 count=4096 2> /dev/null
f=200
script="$f key 0x45 1\n$((f + 1)) key 0x45 0\n"; f=$((f + 20))
for key in 0x51 0x28 0x28 0x28 0x52 0x28 0x52 0x28 0x28 0x28 0x28; do
    script="$script$f key $key 1\n$((f + 1)) key $key 0\n"; f=$((f + 15))
done
script="$script$((f + 40)) key 0x45 1\n$((f + 41)) key 0x45 0\n$((f + 80)) usb 0\n$((f + 140)) quit\n"
(cd "$OUT/usbhd" && printf "$script" | BMAMIGA_USB="$OUT/usbhd/stick" BMAMIGA_REFRESH=50 \
    BMAMIGA_CMDLINE="root=." perl -e 'alarm 300; exec @ARGV' "$SIM" > log.txt 2>&1)
check_cfg usbhd "^dh0=$OUT/usbhd/stick/hd/big\.hdf\$" "a disk image chosen on a USB stick"
check_log usbhd "Drive DH0: .*stick/hd/big\.hdf" "and mounted as DH0:"
check_log usbhd "USB stick 1 out: 0 disk\(s\) ejected, 1 hard drive\(s\) on it" "pulled out, the hard drive on it is said"
# A floppy from the stick is ejected when it is pulled out.
mkdir -p "$OUT/usbdf/stick"
dd if=/dev/zero of="$OUT/usbdf/stick/disk.adf" bs=1024 count=880 2> /dev/null
printf 'df0=%s\n' "$OUT/usbdf/stick/disk.adf" > "$OUT/usbdf/bmamiga.cfg"
(cd "$OUT/usbdf" && printf '300 usb 0\n360 quit\n' | BMAMIGA_USB="$OUT/usbdf/stick" BMAMIGA_REFRESH=50 \
    BMAMIGA_CMDLINE="root=." perl -e 'alarm 300; exec @ARGV' "$SIM" > log.txt 2>&1)
check_log usbdf "DF0: .*stick/disk\.adf" "a floppy from the USB stick"
check_log usbdf "USB stick 1 out: 1 disk\(s\) ejected" "ejected when the stick is pulled out"
check_cfg usbdf "^df0=\$" "and no longer in bmamiga.cfg"

echo "Drives from bmamiga.uae"
# bmamiga.uae's drive (as AmiKit's: a device name and volume name of its
# own) after the menu's DH0:, once each, and again once after a hard reset.
mkdir -p "$OUT/mounts/disks/ak"
printf 'dh0=disks/ak\n' > "$OUT/mounts/bmamiga.cfg"
printf 'filesystem2=rw,AK0:AKTest:disks/ak,0\n' > "$OUT/mounts/bmamiga.uae"
run mounts 50 "$OUT/aros" "" '300 webui coldstart\n600 quit\n'
check_log mounts "Drive AK0: AKTest " "bmamiga.uae's AK0:, named AKTest"
if [ "$(grep -c "Drive AK0: " "$OUT/mounts/log.txt")" -eq "$(grep -c "Drive DH0: " "$OUT/mounts/log.txt")" ] \
    && [ "$(grep -c "Drive " "$OUT/mounts/log.txt")" -ge 4 ]; then
    pass "mounts: with DH0:, once each, after the hard reset too"
else
    fail mounts "the drive list ($(grep "Drive " "$OUT/mounts/log.txt" | tr '\n' ' '))"
fi

fi

if [ $PART = all ] || [ $PART = 3 ]; then
echo "Screen captures (Shift+F12, and the web UI's)"
F12=0x45 DOWN=0x51 ENTER=0x28 ESC=0x29
# key USAGE FRAME: press at FRAME, release two frames later
key() { printf '%d key %s 1\\n%d key %s 0\\n' "$2" "$1" $(($2 + 2)) "$1"; }
# is_capture NAME CAPTURE SHOT...: the PNG in screencaptures/ is the picture of
# one of the screenshots (which have 5, 6 and 5 bits of each colour)
is_capture() {
    local name=$1 capture=$2 shot shots=()
    shift 2
    for shot in "$@"; do shots+=("$OUT/$name/$shot.ppm"); done
    set -- "$name" "$capture"
    if python3 - "$OUT/$1/screencaptures/$2.png" "${shots[@]}" <<'PY'
import struct, sys, zlib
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
    raw, size = zlib.decompress(chunks[b'IDAT']), {2: 3, 3: 1}[mode]
    assert bits == 8 and len(raw) == h * (w * size + 1)
    out = b''
    for y in range(h):
        line = raw[y * (w * size + 1):(y + 1) * (w * size + 1)]
        assert line[0] == 0
        out += line[1:]
    if mode == 3:
        pal = chunks[b'PLTE']
        out = b''.join(pal[i * 3:i * 3 + 3] for i in out)
    return w, h, out
w, h, picture = png(sys.argv[1])
masks = (0xf8, 0xfc, 0xf8)
def is_shot(path):
    _, size, _, frame = open(path, 'rb').read().split(b'\n', 3)
    top = w * (h * 9 // 10) * 3  # without the last lines, where messages are
    return size == b'%d %d' % (w, h) and len(frame) == len(picture) and all(
        (a ^ b) & masks[i % 3] == 0
        for i, (a, b) in enumerate(zip(picture[:top], frame[:top])))
assert any(is_shot(path) for path in sys.argv[2:])
PY
    then
        pass "$1: $2.png is the Amiga's picture"
    else
        fail "$1" "$2.png isn't the Amiga's picture"
    fi
}

# job FRAME JOB: a web UI request (webjob.c), and its answer 40 frames later
job() { printf '%d job %s\\n%d job-result\\n' "$1" "$2" $(($1 + 40)); }
mkdir -p "$OUT/capture/screencaptures"
echo other > "$OUT/capture/screencaptures/000007-other.png"
run capture 50 "$OUT/aros" "" "1200 key 0xe1 1\n1202 key $F12 1\n1202 shot a.ppm\n1203 shot b.ppm\n1204 shot c.ppm\n1204 key $F12 0\n1206 key 0xe1 0\n1460 webui capture\n1460 capture-result\n1460 webui capture\n1475 capture-result\n$(key $F12 1480)1500 shot menu.ppm\n1501 webui capture\n1506 capture-result\n$(key $ESC 1520)1700 quit\n"
check_log capture "Screen capture saved: .*screencaptures/000008-a500\.png" "Shift+F12: numbered after the highest there"
check_log capture "screen capture result: pending" "the web UI waits for the file"
check_log capture "screen capture request: busy" "one web UI request at a time"
check_log capture "screen capture result: 000009-a500\.png" "the web UI gets the name"
check_log capture "screen capture result: failed" "none while the menu is open"
is_capture capture 000008-a500 a b c
if [ "$(cat "$OUT/capture/screencaptures/000007-other.png")" = other ]; then
    pass "capture: files there are left alone"
else
    fail capture "a file there was overwritten"
fi
mkdir -p "$OUT/capturefail"
touch "$OUT/capturefail/screencaptures"
run capturefail 50 "$OUT/aros" "" '600 webui capture\n600 capture-result timeout\n610 webui capture\n625 capture-result\n630 quit\n'
check_log capturefail "screen capture result: timed out" "the web UI can give up"
check_log capturefail "screen capture result: failed" "and hears of a failure"

echo "Disks from the web UI"
mkdir -p "$OUT/media/disks"
dd if=/dev/zero of="$OUT/media/disks/a.adf" bs=1024 count=880 2>/dev/null
cp "$OUT/media/disks/a.adf" "$OUT/media/disks/b.adf"
dd if=/dev/zero of="$OUT/media/disks/hard.hdf" bs=1024 count=10240 2>/dev/null
dd if=/dev/zero of="$OUT/media/disks/cd.iso" bs=2048 count=512 2>/dev/null
run media 50 "$OUT/aros" "" "$(job 600 'insert df0 | disks/a.adf')$(job 650 'insert df1 | disks/b.adf')$(job 700 'insert df2 | disks/a.adf')$(job 750 'insert df2 | disks/cd.iso')$(job 800 'insert df2 | disks/none.adf')$(job 850 'insert dh7 | disks/hard.hdf')$(job 900 media)$(job 950 'eject df1')$(job 1000 'eject df1')$(job 1050 'insert dh0 | disks/hard.hdf')$(job 1200 'insert cd0 | disks/cd.iso')$(job 1350 media)$(job 1400 'eject dh0')$(key $F12 1500)$(job 1520 media)$(job 1570 'eject df0')1650 quit\n"
check_log media "DF0: disks/a\.adf" "a floppy in DF0:"
check_log media '"id":"df1","name":"DF1:","kind":"floppy","inserted":true,"resets":false,"image":"disks/b\.adf"' "another in DF1:, in the list"
check_log media "job result: 409 It is already in DF0:" "not one image in two drives"
check_log media "job result: 409 Not a disk image for that drive" "nor a CD in a floppy drive"
check_log media "job result: 409 The disk image can't be read" "nor a file that isn't there"
check_log media "job result: 400 There is no such drive" "nor a drive that isn't there"
check_log media "job result: 409 There is no disk in it" "an empty drive has nothing to eject"
check_log media "job result: 200 The Amiga was hard reset" "a hard drive hard resets the Amiga"
check_log media '"id":"dh0".*"inserted":true.*"image":"disks/hard\.hdf".*"id":"cd0".*"image":"disks/cd\.iso"' "a hard drive and a CD, in the list"
check_cfg media "^df0=$" "one ejected with the menu open, and saved so"
check_cfg media "^dh0=$" "and the hard drive taken out"

echo "Profiles"
mkdir -p "$OUT/profile/disks"
cp "$OUT/media/disks/a.adf" "$OUT/media/disks/b.adf" "$OUT/profile/disks/"
printf 'model=A500\nchip_ram=1024\nvolume=80\ndf0=disks/a.adf\n' > "$OUT/profile/bmamiga.cfg"
printf 'cpu_24bit_addressing=true\n' > "$OUT/profile/bmamiga.uae"
run profile 50 "$OUT/aros" "" "$(job 600 'create Work 3.1!')$(job 650 'eject df0')$(job 700 'insert df1 | disks/b.adf')$(job 750 profiles)$(job 800 'delete work-3-1')$(job 850 'rename work-3-1 | My "Amiga"')$(job 900 'rename main | Other')$(job 950 'switch work-3-1')$(job 1000 'switch nothere')$(job 1050 profiles)$(job 1100 'switch main')1400 quit\n"
check_log profile '"running":"work-3-1".*"id":"main","name":"Main","machine":"Amiga 500[^"]*".*"drive":"DF0:","image":"a\.adf".*"name":"Work 3\.1!"' "a new profile runs, and is listed with Main"
check_log profile '"name":"My \\"Amiga\\"".*"disks":\[\{"drive":"DF1:","image":"b\.adf"\}\]' "renamed, with its own disks"
check_log profile "job result: 409 The running profile can't be deleted" "the running one can't be deleted"
check_log profile "job result: 409 Main keeps its name" "nor Main renamed"
check_log profile "job result: 409 There is no such profile" "one that isn't there"
check_log profile "is already running" "nor the running one switched to"
check_log profile "job result: 202 OK" "a switch is answered"
check_log profile "reboot requested" "and reboots"
check_cfg profile "^df0=disks/a\.adf" "Main's drives stay Main's"
check_cfg profile "^volume=80" "and the shared settings where they were"
in_file() {
    if grep -Eq "$3" "$OUT/$1/$2" 2>/dev/null; then pass "$1: $4"; else fail "$1" "$4 ($2)"; fi
}
in_file profile profiles/active.txt "^profile=main$" "the one to start with"
in_file profile profiles/work-3-1/bmamiga.cfg "^df1=disks/b\.adf" "its settings are its own"
in_file profile profiles/work-3-1/bmamiga.cfg "^chip_ram=1024" "copied from Main's"
in_file profile profiles/work-3-1/bmamiga.uae "cpu_24bit" "bmamiga.uae too"
if grep -q volume "$OUT/profile/profiles/work-3-1/bmamiga.cfg"; then
    fail profile "a shared setting is in the profile"
else
    pass "profile: without the shared settings"
fi
# The next boots: the other profile, then one that can't be read.
echo "profile=work-3-1" > "$OUT/profile/profiles/active.txt"
printf 'model=A1200\ndf1=disks/b.adf\n' > "$OUT/profile/profiles/work-3-1/bmamiga.cfg"
run profile 50 "$OUT/aros" "" "$(job 600 'delete work-3-1')650 quit\n"
check_log profile "BMAmiga: profile My \"Amiga\"" "it starts at the next boot"
check_log profile "Amiga 1200" "with its model"
check_log profile "DF1: disks/b\.adf" "and disks"
echo "profile=gone" > "$OUT/profile/profiles/active.txt"
run profile 50 "$OUT/aros" "" "$(job 600 profiles)$(job 650 'delete work-3-1')$(job 700 profiles)750 quit\n"
check_log profile "Profile gone can't be read: started Main" "one that can't be read: Main"
check_log profile '"running":"main","message":"Profile gone' "and the web UI says so"
if [ -e "$OUT/profile/profiles/work-3-1" ]; then
    fail profile "the deleted profile is still there"
else
    pass "profile: one deleted, with its folder"
fi
# Menu, Profiles (ten down), New (one down), a name.
run profilemenu 50 "$OUT/aros" "" "$(key $F12 600)$(for i in 1 2 3 4 5 6 7 8 9 10; do key $DOWN $((605 + i * 5)); done)665 shot main.ppm\n$(key $ENTER 670)$(key $DOWN 680)685 shot menu.ppm\n$(key $ENTER 690)700 type Mine\n$(key $ENTER 730)745 shot made.ppm\n$(key $ENTER 750)760 shot after.ppm\n800 quit\n"
in_file profilemenu profiles/mine/profile.txt "^name=Mine$" "New Profile in the menu"
check_log profilemenu "BMAmiga: new profile Mine" "the Amiga runs as it"

echo "The updater (tools/update/test/run_tests.py tests more of it)"
# A card with version 0.0.1's files, one of them changed by the user, and a
# zip with version 99.0.0's.
mkdir -p "$OUT/update/disks" "$OUT/update-new/disks"
echo "old kernel" > "$OUT/update/kernel_2712.img"
echo "old readme" > "$OUT/update/README.txt"
echo "disable_overscan=1" > "$OUT/update/config.txt"
printf 'model=A500\n' > "$OUT/update/bmamiga.cfg"
: > "$OUT/update-history.txt"
gen() { python3 "$ROOT/tools/update/gen_update_manifest.py" "$@" --history "$OUT/update-history.txt" > /dev/null; }
mkdir -p "$OUT/update-old"
cp "$OUT/update"/*.img "$OUT/update"/*.txt "$OUT/update-old/"
gen release --stage "$OUT/update-old" --version v0.0.1 --update-history
echo "gpu_mem=64" >> "$OUT/update/config.txt"
echo "new kernel" > "$OUT/update-new/kernel_2712.img"
echo "new readme" > "$OUT/update-new/README.txt"
echo "disable_overscan=0" > "$OUT/update-new/config.txt"
echo "disks go here" > "$OUT/update-new/disks/README.txt"
gen package --stage "$OUT/update-new" --version v99.0.0 --out "$OUT/update/bmamiga-update.zip"
PGDN=0x4e
UP=0x52
# Not now (one up from the last row): the Amiga starts, nothing changes.
run update 50 "$OUT/aros" "" "100 shot list.ppm\n110 job insert df0 | disks/a.adf\n150 job-result\n$(key $PGDN 160)170 shot end.ppm\n$(key $UP 175)$(key $ENTER 185)700 quit\n"
check_log update "update: /bmamiga-update\.zip found" "a waiting update is found"
check_log update "job result: 409" "no disks from the web UI on its screen"
check_log update "Amiga 500" "Not Now starts the Amiga"
if ppm colour "$OUT/update/list.ppm" 255 137 0 && [ -e "$OUT/update/bmamiga-update.zip" ]; then
    pass "update: its screen"
else
    fail update "no update screen (see out/update/list.ppm), or the zip has gone"
fi
in_file update kernel_2712.img "^old kernel" "Not Now changes nothing"
# Update now (another one up), and yes.
run update 50 "$OUT/aros" "" "$(key $PGDN 100)$(key $UP 110)$(key $UP 120)$(key $ENTER 130)150 shot sure.ppm\n$(key $ENTER 160)300 shot done.ppm\n$(key $ENTER 310)700 quit\n"
check_log update "reboot requested" "then it reboots"
in_file update kernel_2712.img "^new kernel" "the new kernel"
in_file update README.txt "^new readme" "and files"
in_file update disks/README.txt "disks go here" "and a new one"
in_file update config.txt "^gpu_mem=64" "a changed file is kept"
in_file update backup/kernel/vdev/kernel_2712.img "^old kernel" "the old kernel is backed up"
if [ -e "$OUT/update/bmamiga-update.zip" ] || [ -e "$OUT/update/update_tmp" ]; then
    fail update "the zip or update_tmp is still there"
else
    pass "update: the zip and its working files are gone"
fi

echo "Network"
# An A2065 card on SLiRP, from bmamiga.cfg; then SLiRP itself, through
# bmnet, as a network card would use it: an address by DHCP, and a name
# looked up through the PC's DNS server (if the PC is on the Internet).
mkdir -p "$OUT/network"
printf 'amiga_network=a2065\n' > "$OUT/network/bmamiga.cfg"
run network 50 "$OUT/aros" "" '300 quit\n'
check_log network "Card [0-9]+: Z2 0x00e90000 .*7990 Ethernet" "the A2065 card"
check_log network "7990: 'slirp'" "on SLiRP"
run netprobe 50 "$OUT/aros" "" '200 netprobe dhcp\n260 netprobe dns\n500 quit\n'
check_log netprobe "netprobe: DHCP offer of 10\.0\.2\.15" "SLiRP's DHCP gives 10.0.2.15"
if host example.com > /dev/null 2>&1 || nslookup example.com > /dev/null 2>&1; then
    check_log netprobe "netprobe: DNS answer, [1-9][0-9]* answer\(s\), code 0" "a name looked up, out through bmnet"
else
    echo "SKIP  netprobe: DNS (this computer is offline)"
fi

# Wait for Network at Start: the simulator's Wi-Fi is "connecting" for its
# first 100 frames (2 s), then up; a key goes on without it.
BMAMIGA_IP=192.168.1.50 run waitnet 50 "$OUT/aros" "network=wifi wait_for_network=1" '400 quit\n'
check_log waitnet "network up after [12]\.[0-9] s: 192\.168\.1\.50" "the Amiga starts once the network is up"
BMAMIGA_IP=192.168.1.50 run waitskip 50 "$OUT/aros" "network=wifi wait_for_network=1" '20 key 0x2c 1\n21 key 0x2c 0\n400 quit\n'
check_log waitskip "waiting for the network skipped: Wi-Fi connecting" "a key starts it at once"
BMAMIGA_IP=192.168.1.50 run nowait 50 "$OUT/aros" "network=wifi" '400 quit\n'
if grep -Eq "network up after|waiting for the network" "$OUT/nowait/log.txt"; then
    fail nowait "waited for the network with wait_for_network off"
else
    pass "nowait: no waiting with the option off"
fi

if [ -n "${BMAMIGA_ROMS:-}" ] && [ -n "${BMAMIGA_WORKBENCH:-}" ]; then
    echo "Workbench 1.3 (Kickstart from $BMAMIGA_ROMS)"
    mkdir -p "$OUT/wb/disks"
    cp "$BMAMIGA_WORKBENCH" "$OUT/wb/disks/wb13.adf"
    chmod u+w "$OUT/wb/disks/wb13.adf"
    printf 'df0=disks/wb13.adf\n' > "$OUT/wb/bmamiga.cfg"
    # Ctrl+D stops the Startup-Sequence; echo hello at the CLI; then the
    # mouse moves 300 pixels across and 80 down.
    script='2600 key 0xe0 1\n2601 key 0x07 1\n2602 key 0x07 0\n2603 key 0xe0 0\n2650 shot before.ppm\n2700 type echo hello\\n\n2950 shot typed.ppm\n'
    for i in $(seq 0 19); do script="$script$((3000 + i)) mouse 15 4 0\n"; done
    script="${script}3050 shot moved.ppm\n3050 audio\n3051 quit\n"
    run wb 50 "$BMAMIGA_ROMS" "" "$script"
    check_log wb "KS ROM v1\.3|Kickstart ROM.*1\.3|kick13" "Kickstart 1.3 found"
    check_log wb "DF0: disks/wb13\.adf" "Workbench in DF0:"
    check_frames wb
    if ppm differ "$OUT/wb/before.ppm" "$OUT/wb/typed.ppm"; then
        pass "wb: typing reached the CLI"
    else
        fail wb "the CLI didn't change when typed at (see out/wb/typed.ppm)"
    fi
    before=$(ppm pointer "$OUT/wb/typed.ppm")
    after=$(ppm pointer "$OUT/wb/moved.ppm")
    if [ "$before" != none ] && [ "$after" != none ] && [ "$before" != "$after" ] \
        && [ $(( ${after% *} - ${before% *} )) -ge 200 ]; then
        pass "wb: the mouse moves the pointer ($before -> $after)"
    else
        fail wb "the pointer didn't follow the mouse ($before -> $after)"
    fi
fi

if [ -n "${BMAMIGA_ROMS:-}" ] && [ -n "${BMAMIGA_WORKBENCH:-}" ]; then
    echo "A folder as a hard drive, with Workbench 1.3"
    # Workbench from DF0: (still in it after the hard reset that mounts
    # the folder); Ctrl+D, then copy a file to DH0: and read one from it.
    mkdir -p "$OUT/wbdir/disks/work"
    cp "$BMAMIGA_WORKBENCH" "$OUT/wbdir/disks/wb13.adf"
    chmod u+w "$OUT/wbdir/disks/wb13.adf"
    echo "hello from the card" > "$OUT/wbdir/disks/work/hello.txt"
    printf 'df0=disks/wb13.adf\ndh0=disks/work\n' > "$OUT/wbdir/bmamiga.cfg"
    run wbdir 50 "$BMAMIGA_ROMS" "" '2600 key 0xe0 1\n2601 key 0x07 1\n2602 key 0x07 0\n2603 key 0xe0 0\n2700 type copy s:startup-sequence dh0:out.txt\\n\n3100 type type dh0:hello.txt\\n\n3400 shot typed.ppm\n3401 quit\n'
    if [ -s "$OUT/wbdir/disks/work/out.txt" ]; then
        pass "wbdir: the Amiga wrote a file to the folder"
    else
        fail wbdir "no out.txt in the folder (see out/wbdir/typed.ppm)"
    fi
fi

fi

echo
if [ $FAILED -eq 0 ]; then
    echo "All tests passed."
else
    echo "$FAILED test(s) failed."
fi
exit $((FAILED > 0))
