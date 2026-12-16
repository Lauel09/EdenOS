#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B118}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B118}
SRC=$ROOT/BSD/usr.sbin/arp/arp.c
PROBE=$ROOT/tools/tests/B118-nbr-probe.sh
GOLDEN=$ROOT/tools/tests/B118-nbr-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/arp-build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B118-arp-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B118-arp-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK -I$SDK/System/Library/Frameworks/System.framework/PrivateHeaders"
$CC $TCFLAGS -o "$OUT/arp" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B118-arp-build: FAIL cross build arp (log $LOG)" >&2; exit 1; }
file "$OUT/arp" | grep -q arm64 || {
	echo "B118-arp-build: FAIL arp not arm64" >&2; exit 1; }

ARP=$OUT/arp NDP=/usr/sbin/ndp sh "$PROBE" > "$OUT/arp-host-check.txt" 2>&1 || {
	echo "B118-arp-build: FAIL built arp against host golden" >&2
	head -80 "$OUT/arp-host-check.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B118-arp-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B118 %s B118-arp-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B118"
cp -f "$OUT/arp" "$SYSROOT/usr/sbin/arp"
chmod 755 "$SYSROOT/usr/sbin/arp"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B118-nbr-probe"
chmod 755 "$SYSROOT/usr/local/bin/B118-nbr-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B118/B118-nbr-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B118-arp-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/sbin/arp usr/local/bin/B118-nbr-probe \
    usr/local/share/B118/B118-nbr-golden.txt; do
	printf 'B118-arp-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
