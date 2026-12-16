#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B107}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B107}
SRC=$ROOT/BSD/usr.sbin/ifconfig/ifconfig.c
PROBE=$ROOT/tools/tests/B107-ifconfig-probe.sh
GOLDEN=$ROOT/tools/tests/B107-ifconfig-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/ifconfig-build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B107-ifconfig-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B107-ifconfig-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK -I$SDK/System/Library/Frameworks/System.framework/PrivateHeaders"
$CC $TCFLAGS -o "$OUT/ifconfig" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B107-ifconfig-build: FAIL cross build ifconfig (log $LOG)" >&2; exit 1; }
file "$OUT/ifconfig" | grep -q arm64 || {
	echo "B107-ifconfig-build: FAIL ifconfig not arm64" >&2; exit 1; }

IFCONFIG=/sbin/ifconfig sh "$PROBE" gen > "$OUT/host1.txt" 2>&1
IFCONFIG=/sbin/ifconfig sh "$PROBE" gen > "$OUT/host2.txt" 2>&1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
	echo "B107-ifconfig-build: FAIL host output not deterministic" >&2
	head -40 "$OUT/host.diff" >&2
	exit 1
fi
if [ "${B107_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
	echo "B107-ifconfig-build: FAIL host output differs from committed golden" >&2
	head -40 "$OUT/golden.diff" >&2
	exit 1
fi

IFCONFIG=$OUT/ifconfig sh "$PROBE" > "$OUT/host-check.txt" 2>&1 || {
	echo "B107-ifconfig-build: FAIL built ifconfig differs from host golden" >&2
	head -80 "$OUT/host-check.txt" >&2
	exit 1
}

IFCONFIG=$OUT/ifconfig sh "$ROOT/tools/tests/B105-ifconfig-probe.sh" \
    > "$OUT/b105-check.txt" 2>&1 || {
	echo "B107-ifconfig-build: FAIL B105 regression" >&2
	head -40 "$OUT/b105-check.txt" >&2
	exit 1
}

IFCONFIG=$OUT/ifconfig B85_GOLDEN=$ROOT/tools/tests/B85-golden.txt \
    sh "$ROOT/tools/tests/B85-probe.sh" > "$OUT/b85-check.txt" 2>&1 || {
	echo "B107-ifconfig-build: FAIL B85 regression" >&2
	head -40 "$OUT/b85-check.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B107-ifconfig-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B107 %s B107-ifconfig-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B107"
cp -f "$OUT/ifconfig" "$SYSROOT/usr/sbin/ifconfig"
chmod 755 "$SYSROOT/usr/sbin/ifconfig"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B107-ifconfig-probe"
chmod 755 "$SYSROOT/usr/local/bin/B107-ifconfig-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B107/B107-ifconfig-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B107-ifconfig-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/sbin/ifconfig usr/local/bin/B107-ifconfig-probe \
    usr/local/share/B107/B107-ifconfig-golden.txt; do
	printf 'B107-ifconfig-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
