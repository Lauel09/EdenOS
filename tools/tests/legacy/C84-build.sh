#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
COORD=$RT/coord
REALBASE=$RT/build
WORKBASE=$(CDPATH= cd -- "$ROOT/../build" 2>/dev/null && pwd -P || echo "$REALBASE")
SYSROOT=${SYSROOT:-$REALBASE/sysroot-C84}
OUT=$ROOT/out/C84
GOLDEN=$ROOT/tools/tests/C84-lookupprobe.host.txt
UPDATE=${C84_UPDATE_GOLDEN:-0}
LOCK=$COORD/buildlock
mkdir -p "$OUT"

clang -O1 -g -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=11.0 \
    "$ROOT/tools/tests/C84-lookupprobe.c" -o "$OUT/C84-lookupprobe" -lresolv
timeout 240 "$OUT/C84-lookupprobe" > "$OUT/host1.txt" 2> "$OUT/host1.err" || {
    echo "C84-build: FAIL probe rc=$? on host"; cat "$OUT/host1.err"; exit 1; }
timeout 240 "$OUT/C84-lookupprobe" > "$OUT/host2.txt" 2> "$OUT/host2.err" || exit 1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
    echo "C84-build: FAIL host output not deterministic"; cat "$OUT/host.diff"; exit 1
fi
if [ "$UPDATE" = 1 ] || [ ! -f "$GOLDEN" ]; then
    cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
    echo "C84-build: FAIL host output differs from committed golden"
    cat "$OUT/golden.diff"; exit 1
fi
cmp -s "$ROOT/BSD/etc/services" /etc/services || {
    echo "C84-build: FAIL BSD/etc/services differs from host /etc/services"; exit 1; }
cmp -s "$ROOT/BSD/etc/hosts" /etc/hosts || {
    echo "C84-build: FAIL BSD/etc/hosts differs from host /etc/hosts"; exit 1; }
cmp -s "$ROOT/BSD/etc/protocols" /etc/protocols || {
    echo "C84-build: FAIL BSD/etc/protocols differs from host /etc/protocols"; exit 1; }

deadline=$(( $(date +%s) + 1800 ))
until mkdir "$LOCK" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C84-build: FAIL buildlock busy >1800s (owner: $(cat "$LOCK/owner" 2>/dev/null))" >&2
        exit 1; }
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT INT TERM
printf 'C84 %s probe staging\n' "$$" > "$LOCK/owner"

if [ ! -d "$SYSROOT" ]; then
    SRCBASE=$REALBASE/sysroot-arm64
    [ -d "$REALBASE/sysroot-arm64-good" ] && SRCBASE=$REALBASE/sysroot-arm64-good
    [ -d "$REALBASE/sysroot-C82" ] && SRCBASE=$REALBASE/sysroot-C82
    cp -cR "$SRCBASE" "$SYSROOT"
fi
if [ "$WORKBASE" != "$REALBASE" ] && [ ! -e "$WORKBASE/sysroot-C84" ]; then
    ln -s "$SYSROOT" "$WORKBASE/sysroot-C84"
fi
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C84" \
    "$SYSROOT/private/etc" "$SYSROOT/etc"
cp -f "$OUT/C84-lookupprobe" "$SYSROOT/usr/local/bin/C84-lookupprobe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/C84/C84-lookupprobe.host.txt"
cp -f "$ROOT/tools/tests/C84-gate.sh" "$SYSROOT/usr/local/bin/C84-gate"
for f in hosts services protocols resolv.conf; do
    cp -f "$ROOT/BSD/etc/$f" "$SYSROOT/private/etc/$f"
    cp -f "$ROOT/BSD/etc/$f" "$SYSROOT/etc/$f"
    cp -f "$ROOT/BSD/etc/$f" "$SYSROOT/usr/local/share/C84/$f"
done
chmod +x "$SYSROOT/usr/local/bin/C84-lookupprobe" "$SYSROOT/usr/local/bin/C84-gate"
rm -rf "$LOCK"
trap - EXIT INT TERM

echo "C84-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/local/bin/C84-lookupprobe usr/local/share/C84/C84-lookupprobe.host.txt \
    usr/local/bin/C84-gate private/etc/hosts private/etc/services \
    private/etc/protocols private/etc/resolv.conf \
    usr/local/share/C84/services usr/local/share/C84/hosts \
    usr/local/share/C84/protocols usr/local/share/C84/resolv.conf \
    usr/lib/libresolv.9.dylib; do
    echo "  $f $(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
