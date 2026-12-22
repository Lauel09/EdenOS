#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BASE=${BASE:-$ROOT/../build/sysroot-arm64-good/usr/lib/libSystem.B.dylib}
NEW=${1:-$ROOT/../build/sysroot-arm64/usr/lib/libSystem.B.dylib}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
[ -f "$BASE" ] || { echo "C13-umbrella-check: FAIL no baseline $BASE"; exit 2; }
[ -f "$NEW" ] || { echo "C13-umbrella-check: FAIL no candidate $NEW"; exit 2; }
nm -gU "$BASE" | awk '{print $NF}' | sort > "$TMP/base.exp"
nm -gU "$NEW" | awk '{print $NF}' | sort > "$TMP/new.exp"
otool -L "$BASE" | tail -n +3 | awk '{print $1}' | sort > "$TMP/base.dep"
otool -L "$NEW" | tail -n +3 | awk '{print $1}' | sort > "$TMP/new.dep"
comm -23 "$TMP/base.exp" "$TMP/new.exp" > "$TMP/lost.exp"
comm -23 "$TMP/base.dep" "$TMP/new.dep" > "$TMP/lost.dep"
comm -13 "$TMP/base.exp" "$TMP/new.exp" > "$TMP/add.exp"
comm -13 "$TMP/base.dep" "$TMP/new.dep" > "$TMP/add.dep"
rc=0
if [ -s "$TMP/lost.exp" ]; then
	echo "C13-umbrella-check: FAIL lost exports"; cat "$TMP/lost.exp"; rc=1
fi
if [ -s "$TMP/lost.dep" ]; then
	echo "C13-umbrella-check: FAIL lost dependencies"; cat "$TMP/lost.dep"; rc=1
fi
if [ -s "$TMP/add.exp" ]; then
	echo "C13-umbrella-check: note added exports"; cat "$TMP/add.exp"
fi
if [ -s "$TMP/add.dep" ]; then
	echo "C13-umbrella-check: note added dependencies"; cat "$TMP/add.dep"
fi
[ $rc -eq 0 ] && echo "C13-umbrella-check: PASS no export or dependency losses"
exit $rc
