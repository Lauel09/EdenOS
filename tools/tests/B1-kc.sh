#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
TARGET=${1:?usage: B1-kc.sh <sysroot-dir>}
KERNEL=$TARGET/System/Library/Kernels/kernel
KEXTDIR=$TARGET/System/Library/Extensions
KC=$TARGET/System/Library/Kernels/kernelcache
[ -f "$KERNEL" ] || { echo "B1-kc: FAIL no kernel at $KERNEL" >&2; exit 2; }
[ -d "$KEXTDIR" ] || { echo "B1-kc: FAIL no kext dir at $KEXTDIR" >&2; exit 2; }
TMP=$KC.tmp.$$
trap 'rm -f "$TMP"' EXIT INT TERM
python3 "$ROOT/tools/image/kcgen.py" --kernel "$KERNEL" --kext-dir "$KEXTDIR" \
    --out "$TMP" --format coalesced --manifest "$KC.manifest.json" || {
    echo "B1-kc: FAIL kcgen" >&2; exit 1; }
[ -s "$TMP" ] || { echo "B1-kc: FAIL empty kcgen output" >&2; exit 1; }
_magic=$(od -An -tx1 -N4 "$TMP" | tr -d ' \n')
[ "$_magic" = cffaedfe ] || { echo "B1-kc: FAIL bad magic $_magic" >&2; exit 1; }
mv -f "$TMP" "$KC"
echo "B1-kc: PASS $KC $(shasum -a 256 "$KC" | cut -c1-16) from $KEXTDIR"
