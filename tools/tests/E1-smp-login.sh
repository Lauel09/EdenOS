#!/bin/sh
# E1 milestone gate: QEMU -smp 4 boots multi-user to login:, hw.ncpu and
# hw.activecpu are 4, and a 4-thread probe runs on 4 distinct CPUs.
# Floor: -smp 1 still boots multi-user to login: with ncpu/activecpu 1.
# notifyd must never enter its SIGABRT/SIGSEGV respawn loop.
# Usage: sh tools/tests/E1-smp-login.sh [out/E1-smp-login]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/E1-smp-login}
HOST=$OUT.host
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
cd "$ROOT" || exit 2
fail() { echo "E1-smp-login FAIL: $*"; exit 1; }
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
printf 'E1 %s %s smp-login\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"

# 4-CPU multi-user boot.  The marker is arithmetic so the echoed command
# line cannot match --stop-on.
tools/xnu-boot.sh --laptop --no-build --fast --secs 300 \
    --serial-expect 'login: ' --serial-input "$ROOT/tools/tests/E1-smp-login-serial.txt" \
    --stop-on "E1-SMP-LOGIN-STOP-$((6*7))" --out "$OUT" > "$HOST/run.log" 2>&1 || true
S="$OUT/serial.log"
[ -s "$S" ] || fail "no 4-CPU serial log (see $HOST/run.log)"
grep -a '^login: ' "$S" > /dev/null || fail "4-CPU boot never reached login: (see $S)"
grep -a '^E1-SMP-LOGIN-STOP-42' "$S" > /dev/null || fail "probe never completed (see $S)"
grep -a 'killed by signal' "$S" > /dev/null &&
    fail "a process crashed during 4-CPU multi-user boot (see $S)"
ck() { grep -aF "$1" "$S" > /dev/null || fail "missing '$1' in $S"; }
ck 'D3-NCPU=4'
ck 'D3-ACTIVECPU=4'
ck 'D3-THREADS=4'
used=$(grep -a '^D3-CPUS-USED=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
[ -n "$used" ] && [ "$used" -ge 4 ] 2>/dev/null ||
    fail "four threads used only '$used' CPUs"
ids=$(grep -a '^D3-CPUS=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
nids=$(printf '%s\n' "$ids" | tr ',' '\n' | grep -c '^[0-9][0-9]*$')
[ "$nids" -ge 4 ] || fail "CPU id list '$ids' has only $nids ids"

# Floor: one CPU given to QEMU must still boot multi-user to login:.
F="$OUT.floor"
mkdir -p "$F"
A4_QEMU_EXTRA='-smp 1' tools/xnu-boot.sh --laptop --no-build --fast --secs 300 \
    --serial-expect 'login: ' --serial-input "$ROOT/tools/tests/E1-smp-login-floor-serial.txt" \
    --stop-on "E1-SMP-FLOOR-STOP-$((6*7))" --out "$F" > "$HOST/floor.log" 2>&1 || true
FS="$F/serial.log"
[ -s "$FS" ] || fail "floor boot produced no serial log (see $HOST/floor.log)"
grep -a '^login: ' "$FS" > /dev/null || fail "floor never reached login: (see $FS)"
grep -a '^E1-SMP-FLOOR-STOP-42' "$FS" > /dev/null || fail "floor never completed (see $FS)"
grep -a 'killed by signal' "$FS" > /dev/null &&
    fail "a process crashed during -smp 1 boot (see $FS)"
grep -aE '^hw\.(ncpu|activecpu): 1\r*$' "$FS" > /dev/null ||
    fail "floor -smp 1 did not report ncpu/activecpu 1 (see $FS)"

echo "E1-smp-login PASS: login: at -smp 4, ncpu/activecpu=4, CPUs=$ids ($used used); -smp 1 floor PASS"
