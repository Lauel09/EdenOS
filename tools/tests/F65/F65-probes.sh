#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
SYSROOT=${SYSROOT:-$BUILD/sysroot-F65}
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TC=${TC:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}
SRC=$ROOT/tools/tests/F65
OUT=${OUT:-$ROOT/out/F65}
MODE=${1:-all}

mkdir -p "$OUT/host-bin"

host() {
    clang -O1 -o "$OUT/host-bin/F65-urlprops" "$SRC/F65-urlprops.c" -framework CoreFoundation
    "$OUT/host-bin/F65-urlprops" > "$OUT/F65-urlprops.host.1.txt" 2>&1
    "$OUT/host-bin/F65-urlprops" > "$OUT/F65-urlprops.host.2.txt" 2>&1
    diff -u "$OUT/F65-urlprops.host.1.txt" "$OUT/F65-urlprops.host.2.txt"
    cp "$OUT/F65-urlprops.host.2.txt" "$SRC/F65-urlprops.host.txt"
    echo "F65-probes: host golden lines=$(wc -l < "$SRC/F65-urlprops.host.txt" | tr -d ' ')"
}

eden() {
    [ -d "$SDK" ] || { echo "F65-probes: SKIP no SDK at $SDK" >&2; exit 2; }
    [ -d "$SYSROOT" ] || { echo "F65-probes: SKIP no SYSROOT at $SYSROOT" >&2; exit 2; }
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/F65"
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 \
        -o "$SYSROOT/usr/local/bin/F65-urlprops" "$SRC/F65-urlprops.c" -framework CoreFoundation
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 \
        -o "$SYSROOT/usr/local/bin/F65-prefs-diag" "$SRC/F65-prefs-diag.c" -framework CoreFoundation
    cp -f "$SRC/F65-gate.sh" "$SYSROOT/usr/local/bin/F65-gate"
    cp -f "$SRC/F65-urlprops.host.txt" "$SYSROOT/usr/local/share/F65/"
    chmod +x "$SYSROOT/usr/local/bin/F65-gate" "$SYSROOT/usr/local/bin/F65-urlprops" "$SYSROOT/usr/local/bin/F65-prefs-diag"
    shasum -a 256 "$SYSROOT/usr/local/bin/F65-urlprops" "$SYSROOT/usr/local/bin/F65-prefs-diag" \
        "$SYSROOT/usr/local/bin/F65-gate" "$SYSROOT/usr/local/share/F65/F65-urlprops.host.txt"
}

case $MODE in
host) host ;;
eden) eden ;;
all) host; eden ;;
*) echo "usage: $0 host|eden|all" >&2; exit 2 ;;
esac
