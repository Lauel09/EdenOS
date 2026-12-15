#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B85}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$MAIN/../out/B85}
SRC=$ROOT/BSD/usr.sbin/ifconfig/ifconfig.c
PROBE=$ROOT/tools/tests/B85-probe.sh
GOLDEN=$ROOT/tools/tests/B85-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B85-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B85-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

IFCONFIG=/sbin/ifconfig sh "$PROBE" gen > "$OUT/host1.txt" 2>&1
IFCONFIG=/sbin/ifconfig sh "$PROBE" gen > "$OUT/host2.txt" 2>&1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
	echo "B85-build: FAIL host output not deterministic" >&2
	cat "$OUT/host.diff" >&2
	exit 1
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
	echo "B85-build: FAIL host output differs from committed golden" >&2
	cat "$OUT/golden.diff" >&2
	exit 1
fi

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot=$SDK"
$CC $TCFLAGS -o "$OUT/ifconfig" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B85-build: FAIL cross build (log $LOG)" >&2; exit 1; }
file "$OUT/ifconfig" | grep -q arm64 || {
	echo "B85-build: FAIL ifconfig not arm64" >&2; exit 1; }

IFCONFIG=$OUT/ifconfig sh "$PROBE" > "$OUT/host-check.txt" 2>&1 || {
	echo "B85-build: FAIL built ifconfig differs from host ifconfig" >&2
	cat "$OUT/host-check.txt" >&2
	exit 1
}

for o in "-l" "-l -u" "-l -d"; do
	# shellcheck disable=SC2086
	if [ "$(/sbin/ifconfig $o)" != "$("$OUT/ifconfig" $o)" ]; then
		echo "B85-build: FAIL ifconfig $o differs from host" >&2
		exit 1
	fi
done

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B85-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B85 %s B85-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B85"
cp -f "$OUT/ifconfig" "$SYSROOT/usr/sbin/ifconfig"
chmod 755 "$SYSROOT/usr/sbin/ifconfig"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B85-probe"
chmod 755 "$SYSROOT/usr/local/bin/B85-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B85/B85-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B85-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/sbin/ifconfig usr/local/bin/B85-probe \
    usr/local/share/B85/B85-golden.txt; do
	printf 'B85-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
