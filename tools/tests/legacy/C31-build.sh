#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C31 host build: build the probe with the macOS SDK, verify determinism,
# compare with the committed golden and optionally stage into $SYSROOT.
#   tools/tests/C31-build.sh [--update-golden] [--stage]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
if [ -d "$ROOT/../build" ]; then BASE=$(CDPATH= cd -- "$ROOT/../build" && pwd -P); else BASE=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P); fi
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BASE/sysroot-C31}
OUT=$ROOT/out/C31
SRC=tools/tests/C31-probe.c
GOLD=tools/tests/C31-probe.host.txt

UPDATE=0
STAGE=0
for a in "$@"; do
    case $a in
    --update-golden) UPDATE=1 ;;
    --stage) STAGE=1 ;;
    *) echo "C31-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

mkdir -p "$OUT/host" || exit 2
echo "C31-build: host compile"
xcrun clang -O0 -Wall -Wextra -Wno-format -o "$OUT/host/C31probe" "$SRC" -liconv || exit 1
echo "C31-build: host run x2"
"$OUT/host/C31probe" > "$OUT/host/run1.txt" 2>&1 || exit 1
"$OUT/host/C31probe" > "$OUT/host/run2.txt" 2>&1 || exit 1
if ! diff -q "$OUT/host/run1.txt" "$OUT/host/run2.txt" >/dev/null; then
    echo "C31-build: FAIL nondeterministic host output"
    diff "$OUT/host/run1.txt" "$OUT/host/run2.txt" | head -20
    exit 1
fi
if [ "$UPDATE" = 1 ]; then
    cp -f "$OUT/host/run1.txt" "$GOLD"
    echo "C31-build: golden updated ($(wc -l < "$GOLD" | tr -d ' ') lines)"
elif [ -f "$GOLD" ]; then
    if diff -q "$GOLD" "$OUT/host/run1.txt" >/dev/null; then
        echo "C31-build: golden matches"
    else
        echo "C31-build: golden DIFFERS from host output (see $OUT/host/run1.txt)"
        diff "$GOLD" "$OUT/host/run1.txt" | head -20
        exit 1
    fi
fi
"$OUT/host/C31probe" --check "$GOLD" | tail -1

if [ "$STAGE" = 1 ]; then
    deadline=$(( $(date +%s) + 600 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "C31-build: FAIL buildlock busy (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2; exit 1; }
        sleep 3
    done
    printf 'C31 %s C31-build\n' "$$" > "$COORD/buildlock/owner"
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C31"
    cp -f "$OUT/host/C31probe" "$SYSROOT/usr/local/bin/C31probe"
    cp -f "$GOLD" "$SYSROOT/usr/local/share/C31/C31-probe.host.txt"
    shasum -a 256 "$SYSROOT/usr/local/bin/C31probe" "$SYSROOT/usr/local/share/C31/C31-probe.host.txt"
fi
echo "C31-build: OK"
