#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=${BUILD_BASE:-}
if [ -z "$BASE" ]; then
    for cand in "$ROOT/../../build" "$ROOT/../build"; do
        if [ -d "$cand" ]; then
            BASE=$(CDPATH= cd -- "$cand" && pwd -P)
            break
        fi
    done
fi
[ -n "$BASE" ] || { echo "C44-build: FAIL no build tree" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C44}
COORD=${COORD:-$BASE/../coord}
OUT=$ROOT/out/C44
SRC=tools/tests/C44-probe.c
GOLD=tools/tests/C44-probe.host.txt
VARIANTS=tools/tests/C44-probe.variants.txt
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

UPDATE=0
STAGE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    --stage) STAGE=1 ;;
    *) echo "C44-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

if [ -d "$COORD" ]; then
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C44-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C44 %s C44-build\n' "$$" > "$COORD/buildlock/owner"
fi

xcrun clang -O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
    -o "$OUT/host/C44probe" "$SRC"
timeout 120 "$OUT/host/C44probe" > "$OUT/host/run1.txt" 2>&1
timeout 120 "$OUT/host/C44probe" > "$OUT/host/run2.txt" 2>&1
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "C44-build: FAIL nondeterministic host output"
    diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20
    exit 1
fi
grep -q '^c44.end=1$' "$OUT/host/run1.txt" || {
    echo "C44-build: FAIL host run did not reach c44.end"
    tail -5 "$OUT/host/run1.txt"
    exit 1
}
if [ "$UPDATE" = 1 ]; then
    cp -f "$OUT/host/run1.txt" "$GOLD"
    echo "C44-build: golden updated ($(wc -l < "$GOLD" | tr -d ' ') lines)"
elif ! diff -q "$GOLD" "$OUT/host/run1.txt" >/dev/null; then
    echo "C44-build: FAIL host output differs from $GOLD"
    diff "$GOLD" "$OUT/host/run1.txt" | head -20
    exit 1
fi
timeout 120 "$OUT/host/C44probe" --check "$GOLD" "$VARIANTS" > "$OUT/host/selfcheck.txt" 2>&1 || {
    echo "C44-build: FAIL host self-check"
    tail -20 "$OUT/host/selfcheck.txt"
    exit 1
}
grep -q '^C44-CHECK PASS' "$OUT/host/selfcheck.txt" || {
    echo "C44-build: FAIL host self-check marker"
    tail -20 "$OUT/host/selfcheck.txt"
    exit 1
}

xcrun clang -O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
    -arch arm64 -mmacosx-version-min=11.0 \
    -o "$OUT/guest/C44probe" "$SRC"
if [ "$STAGE" = 1 ]; then
    mkdir -p "$SYSROOT/usr/local/share/C44"
    cp -f "$OUT/guest/C44probe" "$SYSROOT/usr/local/share/C44/C44probe"
    cp -f "$GOLD" "$SYSROOT/usr/local/share/C44/C44-golden.txt"
    cp -f "$VARIANTS" "$SYSROOT/usr/local/share/C44/C44-variants.txt"
    shasum -a 256 "$SYSROOT/usr/local/share/C44/C44probe" \
        "$SYSROOT/usr/local/share/C44/C44-golden.txt" \
        "$SYSROOT/usr/local/share/C44/C44-variants.txt"
fi
echo "C44-build: PASS"
