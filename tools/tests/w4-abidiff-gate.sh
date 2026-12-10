#!/bin/sh
# W4 item 5 gate: compare the built SkyLight/CoreGraphics CGS boundary against
# Apple's SDK export lists and report the SkyLight missing count.  The core
# connection/window symbols (W4 backlog item 3) must all be present; the rest
# of the 1400+ CGS/SLS surface is a tracked compatibility gap, not a failure.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
SYSROOT=$BUILD/sysroot
mkdir -p out/W4

[ -f "$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight" ] || {
    echo "w4-abidiff: SkyLight.framework missing from sysroot" >&2; exit 1; }

LOG=out/W4/abidiff.log
python3 -I tools/abidiff.py "$SYSROOT" \
    --csv out/W4/abidiff.csv --details out/W4/abidiff-details.csv > "$LOG"
cat "$LOG"

missing=$(sed -n 's/^SkyLight ABI: .*missing=\([0-9]*\).*/\1/p' "$LOG")
[ -n "$missing" ] || { echo "w4-abidiff: no SkyLight ABI line" >&2; exit 1; }
echo "SkyLight missing count: $missing"

# The core boundary must be complete: CGS aliases in CoreGraphics, SLS
# implementations in SkyLight.  (Names from tools/tests/w4-cgs-targets.txt.)
CG=$SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics
SL=$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight
cg_exports=$(nm -gU "$CG" | awk '{print $NF}')
sl_exports=$(nm -gU "$SL" | awk '{print $NF}')
fail=0
for s in CGSMainConnectionID CGSNewConnection CGSReleaseConnection \
         CGSOrderedWindowNumbers CGSGetOnScreenWindowList CGSGetWindowLevel \
         CGSSetWindowLevel CGSGetWindowBounds CGSMoveWindow CGSOrderWindow \
         CGSGetWindowOwner; do
    printf '%s\n' "$cg_exports" | grep -qx "_$s" || {
        echo "w4-abidiff: CoreGraphics missing $s" >&2; fail=1; }
done
for s in SLSMainConnectionID SLSNewConnection SLSReleaseConnection \
         SLSGetOnScreenWindowList SLSGetWindowLevel SLSSetWindowLevel \
         SLSGetWindowBounds SLSMoveWindow SLSOrderWindow SLSGetWindowOwner; do
    printf '%s\n' "$sl_exports" | grep -qx "_$s" || {
        echo "w4-abidiff: SkyLight missing $s" >&2; fail=1; }
done
[ "$fail" -eq 0 ] || exit 1
echo "w4-abidiff: PASS (SkyLight core complete, missing count tracked above)"
