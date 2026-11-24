#!/bin/sh
# C8 item 2 probe gate (build phase only): the same source must build for
# the Apple host and for the ravynOS guest, and the host reference must
# produce all 21 comparison fields.  Behaviour parity itself is blocked on
# C4's Libc short-circuit (see C8-PATCH-README); the parity check is
# tools/tests/C8-locale-gate.sh and currently reports a specific mismatch.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/C8-probe}
cd "$ROOT" || exit 2
mkdir -p "$OUT"
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

clang -O2 -std=c11 -o "$OUT/c8locale-host" "$HERE/C8-locale.c" \
    > "$OUT-host-build.log" 2>&1 || { echo "C8-probe: host build FAIL"; exit 2; }
"$TC/usr/bin/clang" -O2 -std=c11 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$OUT/c8locale-guest" "$HERE/C8-locale.c" -lSystem \
    > "$OUT-guest-build.log" 2>&1 || { echo "C8-probe: guest build FAIL"; exit 2; }
TZ=UTC LC_ALL=C "$OUT/c8locale-host" > "$OUT.host.txt" 2>&1
n=$(grep -c '^C8L-' "$OUT.host.txt")
if [ "$n" -eq 21 ] && [ -x "$OUT/c8locale-guest" ]; then
    echo "C8-PROBE-GATE: PASS (host+guest build, $n host fields)"
    exit 0
fi
echo "C8-PROBE-GATE: FAIL (host fields=$n)" >&2
exit 1
