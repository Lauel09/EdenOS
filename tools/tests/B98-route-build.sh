#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B98}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B98}
SRC=$ROOT/BSD/sbin/route/route.c
PROBE=$ROOT/tools/tests/B98-route-probe.sh
GOLDEN=$ROOT/tools/tests/B98-route-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/route-build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B98-route-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B98-route-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

ROUTE=/sbin/route sh "$PROBE" gen > "$OUT/route-host1.txt" 2>&1
ROUTE=/sbin/route sh "$PROBE" gen > "$OUT/route-host2.txt" 2>&1
if ! diff -u "$OUT/route-host1.txt" "$OUT/route-host2.txt" > "$OUT/route-host.diff"; then
	echo "B98-route-build: FAIL host output not deterministic" >&2
	cat "$OUT/route-host.diff" >&2
	exit 1
fi
if [ "${B98_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/route-host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/route-host1.txt" > "$OUT/route-golden.diff"; then
	echo "B98-route-build: FAIL host output differs from committed golden" >&2
	cat "$OUT/route-golden.diff" >&2
	exit 1
fi

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK"
$CC $TCFLAGS -o "$OUT/route" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B98-route-build: FAIL cross build (log $LOG)" >&2; exit 1; }
file "$OUT/route" | grep -q arm64 || {
	echo "B98-route-build: FAIL route not arm64" >&2; exit 1; }

ROUTE=$OUT/route sh "$PROBE" > "$OUT/route-host-check.txt" 2>&1 || {
	echo "B98-route-build: FAIL built route differs from host route" >&2
	cat "$OUT/route-host-check.txt" >&2
	exit 1
}

$CC $TCFLAGS -o "$OUT/B98-diag" "$ROOT/tools/tests/B98-diag.c" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B98-route-build: FAIL diag cross build (log $LOG)" >&2; exit 1; }
"$OUT/B98-diag" > "$OUT/diag-host.txt" 2>&1 || true
grep -q DIAG-DONE "$OUT/diag-host.txt" || {
	echo "B98-route-build: FAIL diag host run" >&2; exit 1; }

if [ -f "$ROOT/tools/tests/B81-route-probe.sh" ]; then
	ROUTE=$OUT/route B81_GOLDEN=$ROOT/tools/tests/B81-route-golden.txt \
	    sh "$ROOT/tools/tests/B81-route-probe.sh" > "$OUT/route-b81-check.txt" 2>&1 || {
		echo "B98-route-build: FAIL B81 probe regression" >&2
		cat "$OUT/route-b81-check.txt" >&2
		exit 1
	}
fi

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B98-route-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B98 %s B98-route-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B98"
cp -f "$OUT/route" "$SYSROOT/sbin/route"
chmod 755 "$SYSROOT/sbin/route"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B98-route-probe"
chmod 755 "$SYSROOT/usr/local/bin/B98-route-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B98/B98-route-golden.txt"
cp -f "$OUT/B98-diag" "$SYSROOT/usr/local/bin/B98-diag"
chmod 755 "$SYSROOT/usr/local/bin/B98-diag"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B98-route-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in sbin/route usr/local/bin/B98-route-probe \
    usr/local/bin/B98-diag usr/local/share/B98/B98-route-golden.txt; do
	printf 'B98-route-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
