#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F25 umbrella per-symbol probe driver.
#   F25-probe.sh host   build the probe, run it on the host, refresh the goldens
#   F25-probe.sh guest  run the staged probe on the staged lists, diff the goldens
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MODE=${1:-guest}
UMBRELLAS="Cocoa ApplicationServices CoreServices"

if [ "$MODE" = host ]; then
    ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
    OUT=${F25_OUT:-$ROOT/out/F25}
    LISTS=${F25_LISTS:-$OUT/lists}
    mkdir -p "$OUT"
    /usr/bin/clang -mmacosx-version-min=11.0 -o "$OUT/F25-probe" "$HERE/F25-probe.c" || exit 1
    fail=0
    for u in $UMBRELLAS; do
        "$OUT/F25-probe" "/System/Library/Frameworks/$u.framework/Versions/A/$u" \
            "$LISTS/$u-common.txt" "$LISTS/$u-own.txt" > "$HERE/F25-probe-$u.host.txt" || fail=1
        cat "$HERE/F25-probe-$u.host.txt"
    done
    [ "$fail" -eq 0 ] && echo "F25-RESULT: HOST-GOLDEN" || echo "F25-RESULT: HOST-FAIL"
    exit "$fail"
fi

PROBE=${F25_PROBE:-/usr/local/bin/F25-probe}
SHARE=${F25_SHARE:-/usr/local/share/F25}
T=${TMPDIR:-/tmp}/F25
rm -rf "$T"
mkdir -p "$T" || exit 1
fail=0
for u in $UMBRELLAS; do
    "$PROBE" "/System/Library/Frameworks/$u.framework/Versions/A/$u" \
        "$SHARE/$u-common.txt" "$SHARE/$u-own.txt" > "$T/$u.txt" 2>&1 || fail=1
    if ! diff -u "$SHARE/F25-probe-$u.host.txt" "$T/$u.txt" >> "$T/diff.txt" 2>&1; then
        fail=1
        echo "--- $u probe diff"
        cat "$T/diff.txt"
    fi
    tail -n 2 "$T/$u.txt"
done
[ "$fail" -eq 0 ] && echo "F25-RESULT: PASS" || echo "F25-RESULT: FAIL"
exit "$fail"
