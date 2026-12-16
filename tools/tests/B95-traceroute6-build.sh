#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B95}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B95}
SRC=$ROOT/BSD/usr.sbin/traceroute6/traceroute6.c
PROBE=$ROOT/tools/tests/B95-traceroute6-probe.sh
GOLDEN=$ROOT/tools/tests/B95-traceroute6-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/traceroute6-build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B95-traceroute6-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B95-traceroute6-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

TRACEROUTE6=/usr/sbin/traceroute6 sh "$PROBE" gen > "$OUT/tr6-host1.txt" 2>&1
TRACEROUTE6=/usr/sbin/traceroute6 sh "$PROBE" gen > "$OUT/tr6-host2.txt" 2>&1
if ! diff -u "$OUT/tr6-host1.txt" "$OUT/tr6-host2.txt" > "$OUT/tr6-host.diff"; then
	echo "B95-traceroute6-build: FAIL host output not deterministic" >&2
	head -30 "$OUT/tr6-host.diff" >&2
	exit 1
fi
if [ "${B95_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/tr6-host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/tr6-host1.txt" > "$OUT/tr6-golden.diff"; then
	echo "B95-traceroute6-build: FAIL host output differs from committed golden" >&2
	head -30 "$OUT/tr6-golden.diff" >&2
	exit 1
fi

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK"
$CC $TCFLAGS -o "$OUT/traceroute6" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B95-traceroute6-build: FAIL cross build (log $LOG)" >&2; exit 1; }
file "$OUT/traceroute6" | grep -q arm64 || {
	echo "B95-traceroute6-build: FAIL traceroute6 not arm64" >&2; exit 1; }

TRACEROUTE6=$OUT/traceroute6 B95_TR6_GOLDEN=$GOLDEN sh "$PROBE" \
    > "$OUT/tr6-mine-probe.txt" 2>&1 || {
	echo "B95-traceroute6-build: FAIL built traceroute6 differs from host traceroute6" >&2
	head -30 "$OUT/tr6-mine-probe.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B95-traceroute6-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B95 %s B95-traceroute6-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B95"
cp -f "$OUT/traceroute6" "$SYSROOT/usr/sbin/traceroute6"
chmod 755 "$SYSROOT/usr/sbin/traceroute6"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B95-traceroute6-probe"
chmod 755 "$SYSROOT/usr/local/bin/B95-traceroute6-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B95/B95-traceroute6-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B95-traceroute6-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/sbin/traceroute6 usr/local/bin/B95-traceroute6-probe \
    usr/local/share/B95/B95-traceroute6-golden.txt; do
	printf 'B95-traceroute6-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
