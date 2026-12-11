#!/bin/sh
# E1 milestone gate: QEMU -smp 4 boots multi-user to login:, hw.ncpu and
# hw.activecpu are 4, and a 4-thread probe runs on 4 distinct CPUs.
# Floor: -smp 1 still boots multi-user to login: with ncpu/activecpu 1.
# notifyd must never enter its SIGABRT/SIGSEGV respawn loop.
# Usage: sh tools/tests/E1-smp-login.sh [out-dir]
#
# Arch: default arm64 (project policy: arm64-only build/test), driven
# through A64-gate-boot.sh + A64-interactive.py mode e1smp (lane A10):
# login, sysctl hw.ncpu/hw.activecpu, d3smpprobe, e1commprobe (commpage
# PHYSICAL/LOGICAL/NCPUS bytes -- the 5d6c00eaff notifyd-loop regression
# pin), and a 120 s soak at -smp 4 with no 'killed by signal'
# (bsd/kern/kern_exit.c abnormal-exit log) anywhere in the serial.
# GATE_ARCH=x86_64 selects the legacy xnu-boot.sh path below, unchanged.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)

if [ "${GATE_ARCH:-arm64}" = arm64 ]; then
    OUT=${1:-out/A10/E1-smp-login}
    HOST=$OUT.host
    BUILD=$ROOT/../build
    COORD=$ROOT/../coord
    TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
    SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
    SYSROOT=$BUILD/sysroot-arm64
    cd "$ROOT" || exit 2
    fail() { echo "E1-smp-login FAIL (arm64): $*" >&2; exit 1; }
    mkdir -p "$HOST" "$OUT"
    [ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -ge 10 ] || fail "less than 10 GiB free"
    [ -x "$TOOLS/clang" ] || fail "cross clang missing: $TOOLS/clang"
    [ -d "$SDK" ] || fail "arm64 SDK missing: $SDK"

    # Host first: the probe API must work on macOS before blaming the guest.
    clang -O0 -o "$HOST/smpprobe" tools/tests/D3-smp-probe.c \
        > "$HOST/build.log" 2>&1 || fail "host probe build failed (see $HOST/build.log)"
    "$HOST/smpprobe" > "$HOST/host.txt" 2>&1 || fail "host probe failed (see $HOST/host.txt)"
    grep -q '^D3-CPUS-USED=[1-9]' "$HOST/host.txt" ||
        fail "host probe saw no CPU ids (see $HOST/host.txt)"

    # Stage guest probes into sysroot-arm64 under the build lock (A8 pattern).
    BL=0
    rel_bl() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_dl" ] || fail "buildlock busy >600s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))"
        sleep 2
    done
    BL=1
    printf 'A10 %s E1 probe staging\n' "$$" > "$COORD/buildlock/owner"
    mkdir -p "$SYSROOT/usr/local/bin"
    "$TOOLS/clang" --target=aarch64-apple-darwin -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
        -o "$SYSROOT/usr/local/bin/d3smpprobe" tools/tests/D3-smp-probe.c -lSystem \
        >> "$HOST/build.log" 2>&1 || { rel_bl; fail "guest d3smpprobe build failed (see $HOST/build.log)"; }
    "$TOOLS/clang" --target=aarch64-apple-darwin -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
        -o "$SYSROOT/usr/local/bin/e1commprobe" tools/tests/E1-commprobe.c -lSystem \
        >> "$HOST/build.log" 2>&1 || { rel_bl; fail "guest e1commprobe build failed (see $HOST/build.log)"; }
    rel_bl

    boot_e1() { # OUTDIR SMP -> prints gate-boot exit code
        GATE_OUT="$1" GATE_MODE=e1smp GATE_SMP="$2" \
        GATE_DRIVER_TIMEOUT_S="${E1_DRIVER_TIMEOUT_S:-600}" \
        GATE_TIMEOUT_S="${E1_TIMEOUT_S:-900}" \
            sh "$ROOT/tools/tests/A64-gate-boot.sh" > "$OUT/run-smp$2.log" 2>&1
        echo $?
    }
    rc4=$(boot_e1 "$OUT/boot4" 4)
    S="$OUT/boot4/serial.log"; DL="$OUT/boot4/driver.log"
    [ -s "$S" ] || fail "no -smp 4 serial log (see $OUT/run-smp4.log)"
    grep -a '^login: ' "$S" > /dev/null || fail "-smp 4 boot never reached login: (see $S)"
    ck() { grep -aF "$1" "$S" > /dev/null || fail "missing '$1' in $S"; }
    ck 'D3-NCPU=4'
    ck 'D3-ACTIVECPU=4'
    ck 'D3-THREADS=4'
    ck 'E1-COMM-PHYS=4'
    ck 'E1-COMM-LOGICAL=4'
    ck 'E1-COMM-NCPUS=4'
    ck 'A10-END-SOAK-81'
    used=$(grep -a '^D3-CPUS-USED=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
    [ -n "$used" ] && [ "$used" -ge 4 ] 2>/dev/null ||
        fail "four threads used only '$used' CPUs"
    ids=$(grep -a '^D3-CPUS=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
    nids=$(printf '%s\n' "$ids" | tr ',' '\n' | grep -c '^[0-9][0-9]*$')
    [ "$nids" -ge 4 ] || fail "CPU id list '$ids' has only $nids ids"
    grep -a 'killed by signal' "$S" > /dev/null &&
        fail "a process crashed during/after -smp 4 multi-user boot incl. soak (see $S)"
    [ "$rc4" = 0 ] || fail "driver session failed rc=$rc4 (see $DL, $OUT/run-smp4.log)"
    for c in login sysctl smpprobe commprobe soak; do
        grep -aq "^A10-CHECK $c PASS" "$DL" || fail "driver check '$c' not PASS (see $DL)"
    done
    grep -aq '^A10-CHECK notifyd-present PASS' "$DL" && _nd=yes || _nd=no

    # Floor: one CPU given to QEMU must still boot multi-user to login:.
    rc1=$(boot_e1 "$OUT/boot1" 1)
    FS="$OUT/boot1/serial.log"; DL1="$OUT/boot1/driver.log"
    [ -s "$FS" ] || fail "floor boot produced no serial log (see $OUT/run-smp1.log)"
    grep -a '^login: ' "$FS" > /dev/null || fail "floor never reached login: (see $FS)"
    grep -a 'killed by signal' "$FS" > /dev/null &&
        fail "a process crashed during -smp 1 boot (see $FS)"
    tr -d '\r' < "$FS" | grep -aE '^hw\.(ncpu|activecpu): 1$' > /dev/null ||
        fail "floor -smp 1 did not report ncpu/activecpu 1 (see $FS)"
    grep -a '^D3-NCPU=1' "$FS" > /dev/null ||
        fail "floor probe did not report D3-NCPU=1 (see $FS)"
    [ "$rc1" = 0 ] || fail "floor driver session failed rc=$rc1 (see $DL1)"

    echo "E1-smp-login PASS (arm64): login: at -smp 4, ncpu/activecpu=4, CPUs=$ids ($used used), commpage PHYS/LOGICAL/NCPUS=4, 120s soak clean (notifyd-present=$_nd); -smp 1 floor PASS"
    exit 0
fi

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
