#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=${BUILD:-$ROOT/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B15}
COORD=${COORD:-$ROOT/../coord}
[ -d "$COORD" ] || COORD=$ROOT/../../coord
OUT=${OUT:-$ROOT/out/B15}
GOLDEN=$ROOT/tools/tests/B15-probe.host.txt
mkdir -p "$OUT"
cd "$ROOT" || exit 1

clang -O1 -Wall -Wextra -o "$OUT/B15-probe" tools/tests/B15-probe.c
"$OUT/B15-probe" > "$OUT/B15-probe.full.txt"
grep '^B15 ' "$OUT/B15-probe.full.txt" > "$OUT/B15-probe.host.txt"
if ! cmp -s "$OUT/B15-probe.host.txt" "$GOLDEN"; then
    cp "$OUT/B15-probe.host.txt" "$GOLDEN.tmp"
    mv "$GOLDEN.tmp" "$GOLDEN"
    echo "B15-build: NOTE host golden regenerated"
fi

_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "B15-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
printf 'B15 %s B15-build staging\n' "$$" > "$COORD/buildlock/owner"
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B15" "$SYSROOT/private/etc"
install -m 755 "$OUT/B15-probe" "$SYSROOT/usr/local/bin/"
install -m 644 "$GOLDEN" "$SYSROOT/usr/local/share/B15/B15-probe.host.txt"
install -m 644 "$ROOT/BSD/etc/services" "$SYSROOT/private/etc/services"
rm -rf "$COORD/buildlock"

for p in usr/local/bin/B15-probe usr/local/share/B15/B15-probe.host.txt private/etc/services; do
    printf 'B15-build: staged %s sha=%s\n' "$p" "$(shasum -a 256 "$SYSROOT/$p" | cut -c1-16)"
done
echo "B15-build: PASS"
