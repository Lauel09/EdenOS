#!/bin/sh
# D3 step 3 gate: with QEMU -smp 4, XNU reports hw.ncpu=4 and hw.activecpu=4,
# and four busy threads run on four distinct CPU ids.  Floor: -smp 1 still
# reports one CPU.  Probe source is shared host/guest (no private API).
# Usage: sh tools/tests/D3-smp-gate.sh [out-dir]
#
# Arch: default arm64 (project policy), driven through A64-gate-boot.sh +
# A64-interactive.py mode e1smp (lane A10; probe runs after a multi-user
# login instead of the x86_64 single-user shell -- same sysctl/probe
# checks, and login proves the launchd path the x86_64 gate cannot).
# GATE_ARCH=x86_64 selects the legacy single-user xnu-boot.sh path below,
# unchanged. D3_SMP_NCPU_ONLY=1 (D3-ncpu-gate.sh) checks hw.ncpu only.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)

if [ "${GATE_ARCH:-arm64}" = arm64 ]; then
    OUT=${1:-out/A10/D3-smp}
    HOST=$OUT.host
    BUILD=$ROOT/../build
    COORD=$ROOT/../coord
    TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
    SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
    SYSROOT=$BUILD/sysroot-arm64
    cd "$ROOT" || exit 2
    fail() { echo "D3-smp FAIL (arm64): $*" >&2; exit 1; }
    mkdir -p "$HOST" "$OUT"
    [ "$(df -g "$ROOT" | awk 'NR==2{print $4}')" -ge 10 ] || fail "less than 10 GiB free"
    [ -x "$TOOLS/clang" ] || fail "cross clang missing: $TOOLS/clang"
    [ -d "$SDK" ] || fail "arm64 SDK missing: $SDK"

    clang -O0 -o "$HOST/smpprobe" tools/tests/D3-smp-probe.c \
        > "$HOST/build.log" 2>&1 || fail "host probe build failed (see $HOST/build.log)"
    "$HOST/smpprobe" > "$HOST/host.txt" 2>&1 || fail "host probe failed (see $HOST/host.txt)"
    grep -q '^D3-CPUS-USED=[1-9]' "$HOST/host.txt" ||
        fail "host probe saw no CPU ids (see $HOST/host.txt)"

    BL=0
    rel_bl() { [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }; }
    _dl=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_dl" ] || fail "buildlock busy >600s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))"
        sleep 2
    done
    BL=1
    printf 'A10 %s D3 probe staging\n' "$$" > "$COORD/buildlock/owner"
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
    if [ "${D3_SMP_NCPU_ONLY:-0}" = 1 ]; then
        echo "D3-ncpu PASS (arm64): hw.ncpu=4 with -smp 4 (full 4-AP login gated by E1-smp-login.sh)"
        exit 0
    fi
    ck 'D3-ACTIVECPU=4'
    ck 'D3-THREADS=4'
    ck 'E1-COMM-PHYS=4'
    ck 'E1-COMM-LOGICAL=4'
    ck 'E1-COMM-NCPUS=4'
    used=$(grep -a '^D3-CPUS-USED=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
    [ -n "$used" ] && [ "$used" -ge 4 ] 2>/dev/null ||
        fail "four threads used only '$used' CPUs"
    ids=$(grep -a '^D3-CPUS=' "$S" | tail -1 | tr -d '\r' | cut -d= -f2)
    nids=$(printf '%s\n' "$ids" | tr ',' '\n' | grep -c '^[0-9][0-9]*$')
    [ "$nids" -ge 4 ] || fail "CPU id list '$ids' has only $nids ids"
    grep -a 'killed by signal' "$S" > /dev/null &&
        fail "a process crashed during/after -smp 4 boot incl. soak (see $S)"
    [ "$rc4" = 0 ] || fail "driver session failed rc=$rc4 (see $DL, $OUT/run-smp4.log)"
    for c in login sysctl smpprobe commprobe soak; do
        grep -aq "^A10-CHECK $c PASS" "$DL" || fail "driver check '$c' not PASS (see $DL)"
    done

    # Regression floor: one CPU given to QEMU must still boot and report 1.
    rc1=$(boot_e1 "$OUT/boot1" 1)
    FS="$OUT/boot1/serial.log"
    [ -s "$FS" ] || fail "floor boot produced no serial log (see $OUT/run-smp1.log)"
    grep -a '^login: ' "$FS" > /dev/null || fail "floor never reached login: (see $FS)"
    tr -d '\r' < "$FS" | grep -aE '^hw\.(ncpu|activecpu): 1$' > /dev/null ||
        fail "floor -smp 1 did not report ncpu/activecpu 1 (see $FS)"
    grep -a '^D3-NCPU=1' "$FS" > /dev/null ||
        fail "floor probe did not report D3-NCPU=1 (see $FS)"
    [ "$rc1" = 0 ] || fail "floor driver session failed rc=$rc1 (see $OUT/boot1/driver.log)"

    echo "D3-smp PASS (arm64): hw.ncpu=4, hw.activecpu=4, CPUs=$ids ($used used), commpage=4; floor -smp 1 PASS"
    exit 0
fi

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

# The 4-CPU probe runs from the single-user shell.  Multi-user login with all
# four APs online is gated separately by E1-smp-login.sh (the commpage CPU
# count had to be fixed first); this gate pins the sysctl/probe side only.
# The floor below still boots multi-user at -smp 1.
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
    echo "D3-ncpu PASS: hw.ncpu=4 with -smp 4 (full 4-AP login gated by E1-smp-login.sh)"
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
