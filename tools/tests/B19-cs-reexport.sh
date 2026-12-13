#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# B19 CoreServices umbrella differential probe.
#   B19-cs-reexport.sh host    build and run the host probe, refresh the golden
#   B19-cs-reexport.sh guest   run the staged probe, diff against the golden
#
# Only CoreFoundation's version line is normalized: the umbrella re-exports
# it, but its current version belongs to the CoreFoundation framework lane
# (facts in Docs/compat/B19.md).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}

norm() {
    sed -e 's#^lib /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation cur=.*#lib /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation#'
}

if [ "$MODE" = host ]; then
    OUT=$ROOT/out/B19
    mkdir -p "$OUT"
    /usr/bin/clang -o "$OUT/B19-cs-probe-host" "$HERE/B19-cs-probe.c" \
        -framework CoreServices -mmacos-version-min=10.15 || exit 1
    "$OUT/B19-cs-probe-host" | norm | sort > "$HERE/B19-cs-reexport.host.txt" || exit 1
    cat "$HERE/B19-cs-reexport.host.txt"
    echo "B19-RESULT: HOST-GOLDEN"
    exit 0
fi

GOLDEN=/usr/local/share/B19/B19-cs-reexport.host.txt
T=/tmp/B19
rm -rf "$T"
mkdir -p "$T"
/usr/local/bin/B19-cs-probe | norm | sort > "$T/guest.txt" || { echo "B19-RESULT: FAIL"; exit 1; }
if diff -u "$GOLDEN" "$T/guest.txt" > "$T/diff.txt"; then
    echo "B19-RESULT: PASS"
    exit 0
fi
echo "--- host golden vs guest"
cat "$T/diff.txt"
echo "B19-RESULT: FAIL"
exit 1
