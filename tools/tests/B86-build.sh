#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B86}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B86}
SRC=$ROOT/BSD/usr.bin/host/host.c
PROBE=$ROOT/tools/tests/B86-host-probe.sh
GOLDEN=$ROOT/tools/tests/B86-host-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B86-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B86-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

HOSTBIN=/usr/bin/host sh "$PROBE" gen > "$OUT/host1.txt" 2>&1
HOSTBIN=/usr/bin/host sh "$PROBE" gen > "$OUT/host2.txt" 2>&1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
	echo "B86-build: FAIL host output not deterministic" >&2
	cat "$OUT/host.diff" >&2
	exit 1
fi
if [ "${B86_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
	echo "B86-build: FAIL host output differs from committed golden" >&2
	cat "$OUT/golden.diff" >&2
	exit 1
fi

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK -I$ROOT/BSD/usr.bin/host"
$CC $TCFLAGS -o "$OUT/host" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lresolv -lSystem >>"$LOG" 2>&1 || {
	echo "B86-build: FAIL cross build (log $LOG)" >&2; exit 1; }
file "$OUT/host" | grep -q arm64 || {
	echo "B86-build: FAIL host binary not arm64" >&2; exit 1; }

HOSTBIN=$OUT/host sh "$PROBE" > "$OUT/host-check.txt" 2>&1 || {
	echo "B86-build: FAIL built host differs from host host" >&2
	cat "$OUT/host-check.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B86-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B86 %s B86-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/bin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B86"
cp -f "$OUT/host" "$SYSROOT/usr/bin/host"
chmod 755 "$SYSROOT/usr/bin/host"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B86-host-probe"
chmod 755 "$SYSROOT/usr/local/bin/B86-host-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B86/B86-host-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B86-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/bin/host usr/local/bin/B86-host-probe \
    usr/local/share/B86/B86-host-golden.txt; do
	printf 'B86-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
