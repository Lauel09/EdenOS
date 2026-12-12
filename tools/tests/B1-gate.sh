#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
OUT=${1:-$ROOT/out/B1/gate-$(date +%Y%m%d%H%M%S)}
TARGET=${GATE_SYSROOT:-}
cd "$ROOT" || exit 1
mkdir -p "$OUT"

EDEN_KCGEN=${EDEN_KCGEN:-python}
export EDEN_KCGEN

sh "$ROOT/tools/tests/B1-build.sh" >"$OUT/build.log" 2>&1 || {
    echo "B1-gate: FAIL B1-build (see $OUT/build.log)" >&2
    exit 1
}
BOOTROOT=${TARGET:-$SYSROOT}
for p in usr/local/bin/B1-netprobe usr/local/bin/A13-kextload \
         System/Library/Extensions/IONetworkingFamily.kext \
         System/Library/Extensions/RavynVirtIONet.kext \
         System/Library/Kernels/kernel; do
    [ -e "$BOOTROOT/$p" ] || {
        echo "B1-gate: SKIP missing $BOOTROOT/$p" >&2
        exit 2
    }
done
if [ -n "$TARGET" ]; then
    sh "$ROOT/tools/tests/B1-kc.sh" "$TARGET" || {
        echo "B1-gate: FAIL B1-kc on $TARGET" >&2
        exit 1
    }
else
    echo "B1-gate: WARN no GATE_SYSROOT; booting live sysroot with its existing kernelcache (new kexts will not run)" >&2
fi

GATE_MODE=net GATE_SYSROOT="$BOOTROOT" GATE_OUT="$OUT" exec sh "$ROOT/tools/tests/A64-gate-boot.sh"
