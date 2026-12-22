#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# B20 ApplicationServices/Cocoa umbrella differential probe.
#   B20-as-cocoa-reexport.sh host    build and run the host probe, refresh the golden
#   B20-as-cocoa-reexport.sh guest   run the staged probe, diff against the golden
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-guest}

if [ "$MODE" = host ]; then
    OUT=$ROOT/out/B20
    mkdir -p "$OUT"
    /usr/bin/clang -o "$OUT/B20-as-cocoa-probe-host" "$HERE/B20-as-cocoa-probe.c" \
        -framework ApplicationServices -framework Cocoa \
        -mmacos-version-min=10.15 || exit 1
    "$OUT/B20-as-cocoa-probe-host" | sort > "$HERE/B20-as-cocoa-reexport.host.txt" || exit 1
    cat "$HERE/B20-as-cocoa-reexport.host.txt"
    echo "B20-RESULT: HOST-GOLDEN"
    exit 0
fi

GOLDEN=/usr/local/share/B20/B20-as-cocoa-reexport.host.txt
T=/tmp/B20
rm -rf "$T"
mkdir -p "$T"
/usr/local/bin/B20-as-cocoa-probe | sort > "$T/guest.txt" || { echo "B20-RESULT: FAIL"; exit 1; }
if diff -u "$GOLDEN" "$T/guest.txt" > "$T/diff.txt"; then
    echo "B20-RESULT: PASS"
    exit 0
fi
echo "--- host golden vs guest"
cat "$T/diff.txt"
echo "B20-RESULT: FAIL"
exit 1
