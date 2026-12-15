#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B91 build: compile the imported ping/ping6 for arm64, prove it against the
# macOS host golden, then stage the artifacts into $SYSROOT under the build lock.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B91}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B91}
SRC=$ROOT/BSD/sbin/ping
PROBE=$ROOT/tools/tests/B91-ping-probe.sh
GOLDEN=$ROOT/tools/tests/B91-ping-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B91-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B91-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

PING=/sbin/ping PING6=/sbin/ping6 sh "$PROBE" gen > "$OUT/host1.txt" 2>&1
PING=/sbin/ping PING6=/sbin/ping6 sh "$PROBE" gen > "$OUT/host2.txt" 2>&1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
	echo "B91-build: FAIL host output not deterministic" >&2
	cat "$OUT/host.diff" >&2
	exit 1
fi
if [ "${B91_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
	echo "B91-build: FAIL host output differs from committed golden" >&2
	cat "$OUT/golden.diff" >&2
	exit 1
fi

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK"
$CC $TCFLAGS -DINET -DINET6 -I"$SRC/compat" -I"$SRC" \
	-o "$OUT/ping" "$SRC/main.c" "$SRC/ping.c" "$SRC/ping6.c" \
	"$SRC/utils.c" -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" \
	-lSystem -lm >>"$LOG" 2>&1 || {
	echo "B91-build: FAIL cross build (log $LOG)" >&2; exit 1; }
file "$OUT/ping" | grep -q arm64 || {
	echo "B91-build: FAIL ping not arm64" >&2; exit 1; }
cp -f "$OUT/ping" "$OUT/ping6"

PING=$OUT/ping PING6=$OUT/ping6 sh "$PROBE" > "$OUT/host-check.txt" 2>&1 || {
	echo "B91-build: FAIL built ping/ping6 differ from host golden" >&2
	cat "$OUT/host-check.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B91-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B91 %s B91-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B91"
cp -f "$OUT/ping" "$SYSROOT/sbin/ping"
cp -f "$OUT/ping" "$SYSROOT/sbin/ping6"
chmod 755 "$SYSROOT/sbin/ping" "$SYSROOT/sbin/ping6"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B91-ping-probe"
chmod 755 "$SYSROOT/usr/local/bin/B91-ping-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B91/B91-ping-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B91-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in sbin/ping sbin/ping6 usr/local/bin/B91-ping-probe \
    usr/local/share/B91/B91-ping-golden.txt; do
	printf 'B91-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
