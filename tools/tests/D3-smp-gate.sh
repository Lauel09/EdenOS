#!/bin/sh
# D3 step 3 gate: with QEMU -smp 4, XNU reports hw.ncpu=4 and hw.activecpu=4,
# and four busy threads run on four distinct CPU ids.  Floor: -smp 1 still
# reports one CPU.  Probe source is shared host/guest (no private API).
# Usage: sh tools/tests/D3-smp-gate.sh [out/D3-smp]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/D3-smp}
HOST=$OUT.host
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
cd "$ROOT" || exit 2
fail() { echo "D3-smp FAIL: $*"; exit 1; }
mkdir -p "$HOST" "$OUT"

# Host first: the probe API must work on macOS before blaming the guest.
clang -O0 -o "$HOST/smpprobe" tools/tests/D3-smp-probe.c \
    > "$HOST/build.log" 2>&1 || fail "host probe build failed (see $HOST/build.log)"
"$HOST/smpprobe" > "$HOST/host.txt" 2>&1 || fail "host probe failed (see $HOST/host.txt)"
grep -q '^D3-CPUS-USED=[1-9]' "$HOST/host.txt" ||
    fail "host probe saw no CPU ids (see $HOST/host.txt)"

mkdir -p "$SYSROOT/usr/local/bin"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$SYSROOT/usr/local/bin/d3smpprobe" tools/tests/D3-smp-probe.c \
    >> "$HOST/build.log" 2>&1 ||
    fail "guest probe build failed (see $HOST/build.log)"

SLOT=
release() {
    [ -n "$SLOT" ] && { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null; SLOT=; }
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" "$OUT"/*.qcow2 2>/dev/null
    return 0
}
trap release EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'D3 %s %s smp\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"

# The 4-CPU probe runs from the single-user shell.  With four APs online the
# multi-user launchd bootstrap enters a com.apple.notifyd crash/respawn loop
# before getty, so no login prompt appears (observed: 832 kills in 240 s,
# out/D3-ap-verify1/serial.log); that is a separate userland defect in
# BSD/usr.sbin/notifyd, reported cross-lane.  The floor below still boots
# multi-user at -smp 1.
tools/xnu-boot.sh --laptop --no-build --fast --secs 240 \
    --boot-args -s --serial-input "$ROOT/tools/tests/D3-smp-serial.txt" \
    --stop-on "D3-SMP-STOP-$((6*7))" --out "$OUT" > "$HOST/run.log" 2>&1 || true
S="$OUT/serial.log"
[ -s "$S" ] || fail "no serial log (see $HOST/run.log)"
grep -a '^D3-SMP-STOP-42' "$S" > /dev/null || fail "probe never completed (see $S)"

ck() { grep -aF "$1" "$S" > /dev/null || fail "missing '$1' in $S"; }
ck 'D3-NCPU=4'
# Partial gate for the ncpus fix alone (AP bring-up is still open): leg 2 runs
# D3-smp-gate.sh without this flag for the full milestone check.
if [ "${D3_SMP_NCPU_ONLY:-0}" = 1 ]; then
    echo "D3-ncpu PASS: hw.ncpu=4 with -smp 4 (activecpu/AP bring-up still open)"
    exit 0
fi
ck 'D3-ACTIVECPU=4'
ck 'D3-THREADS=4'
used=$(grep -a '^D3-CPUS-USED=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
[ -n "$used" ] && [ "$used" -ge 4 ] 2>/dev/null ||
    fail "four threads used only '$used' CPUs"
ids=$(grep -a '^D3-CPUS=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
nids=$(printf '%s\n' "$ids" | tr ',' '\n' | grep -c '^[0-9][0-9]*$')
[ "$nids" -ge 4 ] || fail "CPU id list '$ids' has only $nids ids"

# Regression floor: one CPU given to QEMU must still boot and report 1.
F="$OUT.floor"
mkdir -p "$F"
A4_QEMU_EXTRA='-smp 1' tools/xnu-boot.sh --laptop --no-build --fast --secs 240 \
    --serial-expect 'login: ' --serial-input "$ROOT/tools/tests/D3-smp-floor-serial.txt" \
    --stop-on "D3-SMP-FLOOR-STOP-$((6*7))" --out "$F" > "$HOST/floor.log" 2>&1 || true
FS="$F/serial.log"
[ -s "$FS" ] || fail "floor boot produced no serial log (see $HOST/floor.log)"
grep -a '^D3-SMP-FLOOR-STOP-42' "$FS" > /dev/null || fail "floor never completed (see $FS)"
# The serial console echoes CR twice on some boots; allow both.
grep -aE '^hw\.(ncpu|activecpu): 1\r*$' "$FS" > /dev/null ||
    fail "floor -smp 1 did not report ncpu/activecpu 1 (see $FS)"

echo "D3-smp PASS: hw.ncpu=4, hw.activecpu=4, CPUs=$ids ($used used); floor -smp 1 PASS"
