#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=${GATE_SYSROOT:-$BUILD/sysroot-arm64}
OUT=$ROOT/out/B12
IMPORTS=$ROOT/tools/tests/B12-imports.txt
mkdir -p "$OUT"
SEC=$SYSROOT/System/Library/Frameworks/Security.framework/Versions/A/Security
[ -f "$SEC" ] || { echo "B12-closure: SKIP no Security in $SYSROOT"; exit 2; }
dyld_info -exports "$SEC" 2>/dev/null | awk 'NF==2 && $1 ~ /^0x/ {print $2}' | sort -u > "$OUT/exports-Security.txt"
_rc=0
_n=0
while read -r lib sym; do
    _n=$((_n + 1))
    if ! grep -qx "$sym" "$OUT/exports-Security.txt"; then
        printf 'B12-closure.MISSING %s %s\n' "$lib" "$sym"
        _rc=1
    fi
done < "$IMPORTS"
printf 'B12-closure.checked=%d\n' "$_n"
if [ "$_rc" -eq 0 ]; then
    echo "B12-closure: PASS"
else
    echo "B12-closure: FAIL"
    exit 1
fi
