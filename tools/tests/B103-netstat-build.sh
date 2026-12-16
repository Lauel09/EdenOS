#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B103}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B103}
SRC=$ROOT/BSD/usr.sbin/netstat/netstat.c
HOLD=$ROOT/tools/tests/B103-hold.c
PROBE=$ROOT/tools/tests/B103-netstat-probe.sh
GOLDEN=$ROOT/tools/tests/B103-netstat-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/netstat-build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B103-netstat-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B103-netstat-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK -I$SDK/System/Library/Frameworks/System.framework/PrivateHeaders"
$CC $TCFLAGS -o "$OUT/B103-hold" "$HOLD" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B103-netstat-build: FAIL cross build B103-hold (log $LOG)" >&2; exit 1; }
$CC $TCFLAGS -o "$OUT/netstat" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B103-netstat-build: FAIL cross build netstat (log $LOG)" >&2; exit 1; }
file "$OUT/netstat" | grep -q arm64 || {
	echo "B103-netstat-build: FAIL netstat not arm64" >&2; exit 1; }
file "$OUT/B103-hold" | grep -q arm64 || {
	echo "B103-netstat-build: FAIL B103-hold not arm64" >&2; exit 1; }

HOLDENV="B103_HOLD=$OUT/B103-hold"
env $HOLDENV NETSTAT=/usr/sbin/netstat sh "$PROBE" gen > "$OUT/host1.txt" 2>&1
env $HOLDENV NETSTAT=/usr/sbin/netstat sh "$PROBE" gen > "$OUT/host2.txt" 2>&1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
	echo "B103-netstat-build: FAIL host output not deterministic" >&2
	head -40 "$OUT/host.diff" >&2
	exit 1
fi
if [ "${B103_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
	echo "B103-netstat-build: FAIL host output differs from committed golden" >&2
	head -40 "$OUT/golden.diff" >&2
	exit 1
fi

env $HOLDENV NETSTAT=$OUT/netstat sh "$PROBE" > "$OUT/host-check.txt" 2>&1 || {
	echo "B103-netstat-build: FAIL built netstat differs from host golden" >&2
	head -80 "$OUT/host-check.txt" >&2
	exit 1
}

NETSTAT=$OUT/netstat sh "$ROOT/tools/tests/B95-netstat-probe.sh" > "$OUT/b95-check.txt" 2>&1 || {
	echo "B103-netstat-build: FAIL B95 regression" >&2
	head -40 "$OUT/b95-check.txt" >&2
	exit 1
}
NETSTAT=$OUT/netstat sh "$ROOT/tools/tests/B98-netstat-probe.sh" > "$OUT/b98-check.txt" 2>&1 || {
	echo "B103-netstat-build: FAIL B98 regression" >&2
	head -40 "$OUT/b98-check.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B103-netstat-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B103 %s B103-netstat-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B103"
cp -f "$OUT/netstat" "$SYSROOT/usr/sbin/netstat"
chmod 755 "$SYSROOT/usr/sbin/netstat"
cp -f "$OUT/B103-hold" "$SYSROOT/usr/local/bin/B103-hold"
chmod 755 "$SYSROOT/usr/local/bin/B103-hold"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B103-netstat-probe"
chmod 755 "$SYSROOT/usr/local/bin/B103-netstat-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B103/B103-netstat-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B103-netstat-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/sbin/netstat usr/local/bin/B103-hold \
    usr/local/share/B103/B103-netstat-golden.txt; do
	printf 'B103-netstat-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
