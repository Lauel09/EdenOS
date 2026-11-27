#!/bin/sh
# L1 gate: the laptop profile (tools/xnu-boot.sh --laptop) boots the exact
# USB stick image a real UEFI laptop would get, with no SATA disk and the
# root file system in a booter RAM disk (rd=md0).
#
#   1. usb.img is a valid GPT + FAT32 ESP stick image (usbdisk.py verify).
#   2. Serial boot: multi-user login; the guest reports ~8 GiB and root on
#      md0 (st_dev of / equals st_rdev of /dev/md0; the mount name is XNU's generic
#      "root_device", vfs_subr.c:1152).  hw.ncpu is reported as a NOTE:
#      ACPI lists 4 CPUs but only the boot CPU is brought up yet (open SMP
#      defect; a laptop still boots on one CPU).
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
tools/xnu-boot.sh --laptop --no-build --fast --secs 900 \
    --serial-input tools/tests/L1-laptop-serial.txt --serial-expect 'login: ' \
    --stop-on 'L1-DONE-42' --out "$P-serial" > "$P-serial.txt" 2>&1 ||
    fail "serial boot script failed (see $P-serial.txt)"
grep -q 'usbdisk: OK' "$P-serial.txt" || fail "usb.img did not verify (see $P-serial.txt)"
S="$P-serial/serial.log"
grep -aq 'L1-DONE-42' "$S" || fail "never reached L1-DONE marker (see $S)"
ncpu=$(grep -a '^L1-NCPU=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
mem=$(grep -a '^L1-MEMSIZE=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
rootline=$(grep -a '^L1-ROOT=' "$S" | tail -1 | tr -d '\r')
rootdev=$(echo "$rootline" | sed -n 's/^L1-ROOT=\([^ ]*\) .*/\1/p')
md0dev=$(echo "$rootline" | sed -n 's/.* MD0=\(.*\)$/\1/p')
echo "L1 guest: ncpu=$ncpu memsize=$mem root=$rootdev md0=$md0dev"
[ -n "$rootdev" ] && [ "$rootdev" = "$md0dev" ] ||
    fail "root st_dev '$rootdev' is not /dev/md0 ('$md0dev')"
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
tools/tests/D2-nouart-gate.sh --out-prefix "$P-nouart" > "$P-nouart-gate.txt" 2>&1 ||
    fail "no-serial boot did not reach the GUI (see $P-nouart-gate.txt)"

rm -f "$P-serial/root.img"
echo "L1 PASS: usb.img verified; login on md0 with $ncpu CPUs, $mem bytes; screen live without serial"
