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
PY=python3
if ! "$PY" -c 'import plistlib' >/dev/null 2>&1; then
    if [ -x /usr/bin/python3 ] && /usr/bin/python3 -c 'import plistlib' >/dev/null 2>&1; then
        PY=/usr/bin/python3
    fi
fi
"$PY" "$ROOT/tools/image/kcgen.py" --kernel "$KERNEL" --kext-dir "$KEXTDIR" \
    --out "$TMP" --format coalesced --manifest "$KC.manifest.json" || {
    echo "B1-kc: FAIL kcgen" >&2; exit 1; }
[ -s "$TMP" ] || { echo "B1-kc: FAIL empty kcgen output" >&2; exit 1; }
_magic=$(od -An -tx1 -N4 "$TMP" | tr -d ' \n')
[ "$_magic" = cffaedfe ] || { echo "B1-kc: FAIL bad magic $_magic" >&2; exit 1; }
mv -f "$TMP" "$KC"
if command -v shasum >/dev/null 2>&1; then
    _kc_sha=$(shasum -a 256 "$KC" | cut -c1-16)
else
    _kc_sha=$(sha256sum "$KC" | cut -c1-16)
fi
echo "B1-kc: PASS $KC $_kc_sha from $KEXTDIR"
