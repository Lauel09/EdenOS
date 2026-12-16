#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B99 build: cross-build ping/ping6 for arm64, prove against the macOS
# host golden (B99 probe), the B91 regression golden, and literal -i
# denial text on the host; stage into $SYSROOT under the build lock.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B99}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B99}
SRC=$ROOT/BSD/sbin/ping
PROBE=$ROOT/tools/tests/B99-ping-probe.sh
GOLDEN=$ROOT/tools/tests/B99-ping-golden.txt
PROBE91=$ROOT/tools/tests/B91-ping-probe.sh
GOLDEN91=$ROOT/tools/tests/B91-ping-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B99-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B99-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

PING=/sbin/ping PING6=/sbin/ping6 sh "$PROBE" gen > "$OUT/host1.txt" 2>&1
PING=/sbin/ping PING6=/sbin/ping6 sh "$PROBE" gen > "$OUT/host2.txt" 2>&1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
	echo "B99-build: FAIL host output not deterministic" >&2
	cat "$OUT/host.diff" >&2
	exit 1
fi
if [ "${B99_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
	echo "B99-build: FAIL host output differs from committed golden" >&2
	cat "$OUT/golden.diff" >&2
	exit 1
fi

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK"
$CC $TCFLAGS -DINET -DINET6 -I"$SRC/compat" -I"$SRC" \
	-o "$OUT/ping" "$SRC/main.c" "$SRC/ping.c" "$SRC/ping6.c" \
	"$SRC/utils.c" -L"$SDK/usr/lib" -L"$SDK/usr/lib/system" \
	-lSystem -lm >>"$LOG" 2>&1 || {
	echo "B99-build: FAIL cross build (log $LOG)" >&2; exit 1; }
file "$OUT/ping" | grep -q arm64 || {
	echo "B99-build: FAIL ping not arm64" >&2; exit 1; }
cp -f "$OUT/ping" "$OUT/ping6"

# Literal -i denial parity on the host (non-root; the guest probe uses
# the uid-aware IRULE token because the warm guest runs as root).
lit() {
	prog=$1; hostbin=$2; builtbin=$3; shift 3
	hrc=0; hout=$(timeout 10 "$hostbin" "$@" 2>&1) || hrc=$?
	brc=0; bout=$(timeout 10 "$builtbin" "$@" 2>&1) || brc=$?
	if [ "$hout" != "$bout" ] || [ "$hrc" != "$brc" ]; then
		echo "B99-build: FAIL literal $prog $* (host rc=$hrc, built rc=$brc)" >&2
		printf 'host: %s\nbuilt: %s\n' "$hout" "$bout" >&2
		exit 1
	fi
}
lit ping /sbin/ping "$OUT/ping" -c 1 -i 0 127.0.0.1
lit ping /sbin/ping "$OUT/ping" -c 1 -i 0.001 127.0.0.1
lit ping /sbin/ping "$OUT/ping" -c 1 -i -1 127.0.0.1
lit ping6 /sbin/ping6 "$OUT/ping6" -c 1 -i 0 ::1
lit ping6 /sbin/ping6 "$OUT/ping6" -c 1 -i 0.001 ::1
lit ping6 /sbin/ping6 "$OUT/ping6" -c 1 -i -1 ::1

PING=$OUT/ping PING6=$OUT/ping6 sh "$PROBE" > "$OUT/host-check.txt" 2>&1 || {
	echo "B99-build: FAIL built ping/ping6 differ from host golden" >&2
	cat "$OUT/host-check.txt" >&2
	exit 1
}
PING=$OUT/ping PING6=$OUT/ping6 sh "$PROBE91" > "$OUT/host-check91.txt" 2>&1 || {
	echo "B99-build: FAIL B91 regression golden differs" >&2
	cat "$OUT/host-check91.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B99-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B99 %s B99-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B99" \
	"$SYSROOT/usr/local/share/B91"
cp -f "$OUT/ping" "$SYSROOT/sbin/ping"
cp -f "$OUT/ping" "$SYSROOT/sbin/ping6"
chmod 755 "$SYSROOT/sbin/ping" "$SYSROOT/sbin/ping6"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B99-ping-probe"
chmod 755 "$SYSROOT/usr/local/bin/B99-ping-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B99/B99-ping-golden.txt"
cp -f "$PROBE91" "$SYSROOT/usr/local/bin/B91-ping-probe"
chmod 755 "$SYSROOT/usr/local/bin/B91-ping-probe"
cp -f "$GOLDEN91" "$SYSROOT/usr/local/share/B91/B91-ping-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B99-build: PASS host golden $(grep -c . "$GOLDEN") lines, B91 regression PASS, -i literals PASS"
for f in sbin/ping sbin/ping6 usr/local/bin/B99-ping-probe \
    usr/local/share/B99/B99-ping-golden.txt usr/local/bin/B91-ping-probe \
    usr/local/share/B91/B91-ping-golden.txt; do
	printf 'B99-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
