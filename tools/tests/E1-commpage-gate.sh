#!/bin/sh
# E1 commpage gate: with QEMU -smp 4, the two CPU-count bytes userland malloc
# reads must match the guest's actual CPU count.  The expected-values file is
# E1-commprobe.host.txt (not a host run: the host is arm64; each check cites
# the Apple SDK source line).  Comparison is per check, never by totals.
# Usage: sh tools/tests/E1-commpage-gate.sh [out/E1-commpage-gate]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/E1-commpage-gate}
HOST=$OUT.host
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
cd "$ROOT" || exit 2
fail() { echo "E1-commpage FAIL: $*"; exit 1; }
mkdir -p "$HOST" "$OUT"

# Expected values are checked against their cited sources, not guest output.
[ -f "$ROOT/tools/tests/E1-commprobe.host.txt" ] ||
    fail "missing expected-values file E1-commprobe.host.txt"
grep -q '^#  - SDK: Kernel/xnu/osfmk/i386/cpu_capabilities.h:197-198' \
    "$ROOT/tools/tests/E1-commprobe.host.txt" ||
    fail "expected-values file lost its source citations"
mkdir -p "$SYSROOT/usr/local/bin"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$SYSROOT/usr/local/bin/e1commprobe" tools/tests/E1-commprobe.c \
    > "$HOST/build.log" 2>&1 || fail "guest probe build failed (see $HOST/build.log)"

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
printf 'E1 %s %s commpage-gate\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"

tools/xnu-boot.sh --laptop --no-build --fast --secs 180 --boot-args -s \
    --serial-input "$ROOT/tools/tests/E1-commprobe-serial.txt" \
    --stop-on "E1-COMM-STOP-$((6*7))" --out "$OUT" > "$HOST/run.log" 2>&1 || true
S="$OUT/serial.log"
[ -s "$S" ] || fail "no serial log (see $HOST/run.log)"
grep -a '^E1-COMM-STOP-42' "$S" > /dev/null || fail "probe never completed (see $S)"

# Per check: expected line from the cited expected-values file, observed line
# from the guest.  Report the specific mismatching check.
while IFS= read -r want; do
    case "$want" in
        E1-COMM-*|E1-SYSCTL-*)
            got=$(grep -aF "$want" "$S" | tail -1 | tr -d '\r') || true
            [ "$got" = "$want" ] ||
                fail "check '$want': guest got '${got:-<missing>}' (see $S)"
            echo "PASS $want"
            ;;
    esac
done < "$ROOT/tools/tests/E1-commprobe.host.txt"

echo "E1-commpage PASS: all checks match the cited expected values"
