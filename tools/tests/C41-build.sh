#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C41 host/guest build for the malloc/blocks/platform differential probe.
#   tools/tests/C41-build.sh [--update-golden] [--stage]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer/Platforms/ravynOS.platform/Developer/SDKs" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C41-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C41}
COORD=$BASE/../coord
OUT=$ROOT/out/C41
SRC=tools/tests/C41-probe.c
GOLD=tools/tests/C41-probe.host.txt
VARIANTS=tools/tests/C41-probe.variants.txt
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

UPDATE=0
STAGE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    --stage) STAGE=1 ;;
    *) echo "C41-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C41-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'C41 %s C41-build\n' "$$" > "$COORD/buildlock/owner"

xcrun clang -O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
    -o "$OUT/host/C41probe" "$SRC"
"$OUT/host/C41probe" > "$OUT/host/run1.txt" 2>&1
"$OUT/host/C41probe" > "$OUT/host/run2.txt" 2>&1
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "C41-build: FAIL nondeterministic host output"
    diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20
    exit 1
fi
if [ "$UPDATE" = 1 ]; then
    cp -f "$OUT/host/run1.txt" "$GOLD"
    echo "C41-build: golden updated ($(wc -l < "$GOLD" | tr -d ' ') lines)"
elif ! diff -q "$GOLD" "$OUT/host/run1.txt" >/dev/null; then
    echo "C41-build: FAIL host output differs from $GOLD"
    diff "$GOLD" "$OUT/host/run1.txt" | head -20
    exit 1
fi
"$OUT/host/C41probe" --check "$GOLD" "$VARIANTS" > "$OUT/host/selfcheck.txt" 2>&1 || {
    echo "C41-build: FAIL host self-check"
    tail -20 "$OUT/host/selfcheck.txt"
    exit 1
}
grep -q '^C41-CHECK PASS' "$OUT/host/selfcheck.txt" || {
    echo "C41-build: FAIL host self-check marker"
    tail -20 "$OUT/host/selfcheck.txt"
    exit 1
}

xcrun clang -O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
    -arch arm64 -mmacosx-version-min=26.0 \
    -o "$OUT/guest/C41probe" "$SRC"
if [ "$STAGE" = 1 ]; then
    mkdir -p "$SYSROOT/usr/local/share/C41"
    cp -f "$OUT/guest/C41probe" "$SYSROOT/usr/local/share/C41/C41probe"
    cp -f "$GOLD" "$SYSROOT/usr/local/share/C41/C41-golden.txt"
    cp -f "$VARIANTS" "$SYSROOT/usr/local/share/C41/C41-variants.txt"
    shasum -a 256 "$SYSROOT/usr/local/share/C41/C41probe" \
        "$SYSROOT/usr/local/share/C41/C41-golden.txt" \
        "$SYSROOT/usr/local/share/C41/C41-variants.txt"
fi
echo "C41-build: PASS"
