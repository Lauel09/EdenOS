#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build the F176 differential probe on the host, pin the golden output
# (two identical runs required), and optionally build/install the guest side.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
OUT=$ROOT/../../out/F176
SRC=$ROOT/tools/tests/F176-corevideo-accelerate
SYSROOT=${SYSROOT:-$BUILD/sysroot-F176}
SDK=${SDK:-$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TOOLS=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin

mkdir -p "$OUT/host" "$SRC/golden"

echo "F176-probes: host build"
clang -O2 -w -arch arm64 -Wno-deprecated-declarations \
    -o "$OUT/host/f176-probe" "$SRC/F176-probe.c" \
    -framework CoreVideo -framework Accelerate -framework IOSurface -framework CoreFoundation

echo "F176-probes: host golden x2"
timeout 30 "$OUT/host/f176-probe" > "$OUT/host/run1.txt" 2>"$OUT/host/run1.err" || true
timeout 30 "$OUT/host/f176-probe" > "$OUT/host/run2.txt" 2>"$OUT/host/run2.err" || true
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "F176-probes: FAIL host runs differ" >&2
    diff -u "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20 >&2
    exit 1
fi
cp "$OUT/host/run1.txt" "$SRC/golden/f176-probe.host.txt"
echo "F176-probes: golden lines $(wc -l < "$SRC/golden/f176-probe.host.txt" | tr -d ' ')"

if [ "${GUEST:-yes}" = yes ]; then
    [ -d "$SDK" ] || { echo "F176-probes: SKIP no SDK at $SDK" >&2; exit 2; }
    [ -d "$SYSROOT" ] || { echo "F176-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }
    COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
    deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "F176-probes: buildlock busy" >&2; exit 1; }
        sleep 5
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'F176 %s probe install\n' "$$" > "$COORD/buildlock/owner"
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/F176"
    cp "$OUT/host/f176-probe" "$SYSROOT/usr/local/bin/f176-probe"
    chmod 755 "$SYSROOT/usr/local/bin/f176-probe"
    cp "$SRC/golden/f176-probe.host.txt" "$SYSROOT/usr/local/share/F176/f176-golden.txt"
    chmod 644 "$SYSROOT/usr/local/share/F176/f176-golden.txt"
    cp "$SRC/F176-gate" "$SYSROOT/usr/local/bin/F176-gate"
    chmod 755 "$SYSROOT/usr/local/bin/F176-gate"
    rm -rf "$COORD/buildlock"
    trap - EXIT INT TERM
    echo "F176-probes: artifacts"
    shasum -a 256 "$SYSROOT/usr/local/bin/f176-probe" \
        "$SYSROOT/usr/local/share/F176/f176-golden.txt" "$SYSROOT/usr/local/bin/F176-gate"
fi
echo "F176-probes: PASS"
