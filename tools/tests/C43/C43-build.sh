#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C43 host/guest build for the dyld runtime differential probe.
#   tools/tests/C43/C43-build.sh [--update-golden] [--stage]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer/Platforms/ravynOS.platform/Developer/SDKs" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C43-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C43}
COORD=$BASE/../coord
OUT=$ROOT/out/C43
SRC=tools/tests/C43/C43-probe.c
LIBSRC=tools/tests/C43/C43-envlib.c
GOLD=tools/tests/C43/C43-probe.host.txt
VARIANTS=tools/tests/C43/C43-variants.txt
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

UPDATE=0
STAGE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    --stage) STAGE=1 ;;
    *) echo "C43-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C43-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'C43 %s C43-build\n' "$$" > "$COORD/buildlock/owner"

make_support() {
    dir=$1
    shift
    mkdir -p "$dir/sfx" "$dir/root/usr/lib" "$dir/Fw/C43Fw.framework"
    xcrun clang "$@" -dynamiclib -install_name libC43env.dylib -o "$dir/libC43env.dylib" "$LIBSRC"
    xcrun clang "$@" -dynamiclib -install_name libC43fb.dylib -o "$dir/libC43fb.dylib" "$LIBSRC"
    cp -f "$dir/libC43env.dylib" "$dir/sfx/libC43env_sfx.dylib"
    cp -f "$dir/libC43env.dylib" "$dir/root/usr/lib/libC43env.dylib"
    cp -f "$dir/libC43env.dylib" "$dir/Fw/C43Fw.framework/C43Fw"
}

xcrun clang -O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
    -o "$OUT/host/C43probe" "$SRC"
make_support "$OUT/host/support"
"$OUT/host/C43probe" "$OUT/host/support" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/C43probe" "$OUT/host/support" > "$OUT/host/run2.txt" 2>&1
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "C43-build: FAIL nondeterministic host output"
    diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20
    exit 1
fi
if [ "$UPDATE" = 1 ]; then
    cp -f "$OUT/host/run1.txt" "$GOLD"
    echo "C43-build: golden updated ($(wc -l < "$GOLD" | tr -d ' ') lines)"
elif ! diff -q "$GOLD" "$OUT/host/run1.txt" >/dev/null; then
    echo "C43-build: FAIL host output differs from $GOLD"
    diff "$GOLD" "$OUT/host/run1.txt" | head -20
    exit 1
fi
"$OUT/host/C43probe" --check "$GOLD" "$VARIANTS" "$OUT/host/support" > "$OUT/host/selfcheck.txt" 2>&1 || {
    echo "C43-build: FAIL host self-check"
    tail -20 "$OUT/host/selfcheck.txt"
    exit 1
}
grep -q '^C43-CHECK PASS' "$OUT/host/selfcheck.txt" || {
    echo "C43-build: FAIL host self-check marker"
    tail -20 "$OUT/host/selfcheck.txt"
    exit 1
}

xcrun clang -O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
    -arch arm64 -mmacosx-version-min=26.0 \
    -o "$OUT/guest/C43probe" "$SRC"
make_support "$OUT/guest/support" -arch arm64 -mmacosx-version-min=26.0
if [ "$STAGE" = 1 ]; then
    DEST=$SYSROOT/usr/local/share/C43
    rm -rf "$DEST"
    mkdir -p "$DEST"
    cp -f "$OUT/guest/C43probe" "$DEST/C43probe"
    cp -R "$OUT/guest/support/." "$DEST/"
    cp -f "$GOLD" "$DEST/C43-golden.txt"
    cp -f "$VARIANTS" "$DEST/C43-variants.txt"
    find "$DEST" -type f | sort | while read -r f; do
        shasum -a 256 "$f"
    done
fi
echo "C43-build: PASS"
