#!/bin/sh
# L1 gate: the laptop profile (tools/xnu-boot.sh --laptop) boots the exact
# USB stick image a real UEFI laptop would get, with no SATA disk and the
# root file system on its own Apple_HFS GPT partition on the USB stick.
# (The old RAM-disk option, rd=md0 + ravyn/root.img, stays available as
# tools/xnu-boot.sh --laptop --ramdisk and is covered by usbdisk proto tests.)
#
#   1. usb.img is a valid GPT + FAT32 ESP + Apple_HFS root partition stick
#      image (usbdisk.py verify).
#   2. Serial boot: multi-user login; the guest reports ~8 GiB and root on
#      the USB partition (BSD root disk*s2 via boot-uuid-media, never md0).
#      hw.ncpu is reported as a NOTE: ACPI lists 4 CPUs but only the boot CPU
#      is brought up yet (open SMP defect; a laptop still boots on one CPU).
#   3. No-serial boot (as on a laptop without COM1): a late screendump shows
#      the graphical console (tools/tests/D2-nouart-gate.sh, fbcheck.py).
#
# Usage: tools/tests/L1-laptop-gate.sh [--out-prefix out/L1]
# Prints PASS or the first specific failure; exit 0/1.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
P=out/L1
[ "${1:-}" = --out-prefix ] && P=$2
fail() { echo "L1 FAIL: $*"; exit 1; }

# 1+2: serial boot (also builds and verifies usb.img).
sh tools/xnu-boot.sh --arch x86_64 --laptop --no-build --fast --secs 900 \
    --serial-input tools/tests/L1-laptop-serial.txt --serial-expect 'login: ' \
    --stop-on 'L1-DONE-42' --out "$P-serial" > "$P-serial.txt" 2>&1 ||
    fail "serial boot script failed (see $P-serial.txt)"
grep -q 'usbdisk: OK' "$P-serial.txt" || fail "usb.img did not verify (see $P-serial.txt)"
S="$P-serial/serial.log"
grep -aq 'L1-DONE-42' "$S" || fail "never reached L1-DONE marker (see $S)"
ncpu=$(grep -a '^L1-NCPU=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
mem=$(grep -a '^L1-MEMSIZE=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
rootline=$(grep -a '^L1-ROOT=' "$S" | tail -1 | tr -d '\r')
rootdev=$(echo "$rootline" | sed -n 's/^L1-ROOT=\([^ ]*\).*/\1/p')
mountline=$(grep -a '^L1-MOUNT=' "$S" | tail -1 | tr -d '\r')
md0line=$(grep -a '^L1-MD0=' "$S" | tail -1 | tr -d '\r')
echo "L1 guest: ncpu=$ncpu memsize=$mem root=$rootdev md0=$md0line"
[ -n "$rootdev" ] || fail "missing L1-ROOT line"
case "$rootdev" in
    *,*) ;;
    *) fail "root st_dev '$rootdev' is not a device major,minor" ;;
esac
case "$md0line" in
    *"No such file"*|*"not found"*) ;;
    *) fail "partition-root boot should not create /dev/md0: $md0line" ;;
esac
printf '%s\n' "$mountline" | grep -q 'L1-MOUNT=.*root_device' ||
    fail "root is not mounted on the USB root partition: $mountline"
grep -aq 'BSD root: md0' "$S" && fail "partition-root boot mounted md0"
grep -aq 'RAVYNROOT@2' "$S" ||
    fail "kernel did not mount the RAVYNROOT USB GPT partition"
if grep -aq 'Still waiting for root device' "$S"; then
    fail "boot logged Still waiting for root device"
fi
[ "$ncpu" = 4 ] || echo "L1 NOTE: hw.ncpu=$ncpu of 4 (-smp 4): $(grep -ac 'ACPICPU::start' "$S") ACPICPU started, SMP bring-up is an open defect"
# The loader keeps serial=3 only when a UART exists; a serial boot must still
# have it (xnu osfmk/i386/i386_init.c:755 logs the parsed serialmode).
grep -aq 'Serial mode specified: 00000003' "$S" ||
    fail "serial boot lost serial=3 (see $S)"
# 8 GiB minus firmware reservations; anything under 7 GiB means RAM was lost.
[ -n "$mem" ] && [ "$mem" -ge 7516192768 ] 2>/dev/null ||
    fail "hw.memsize is '$mem', expected >= 7 GiB of the 8 GiB given"

# 3: no serial port at all; judge the run by the screen only.  Dump *after*
#    boot: xnu-boot.sh --screendump without a marker fires on the first
#    watcher tick (~1 s) and catches OVMF's initial VGA banner instead.
sh tools/tests/D2-nouart-gate.sh --out-prefix "$P-nouart" > "$P-nouart-gate.txt" 2>&1 ||
    fail "no-serial boot did not reach the GUI (see $P-nouart-gate.txt)"

rm -f "$P-serial/root.img"
echo "L1 PASS: usb.img verified; login on USB root partition with $ncpu CPUs, $mem bytes; screen live without serial"
