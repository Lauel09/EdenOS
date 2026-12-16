#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B116}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$MAIN/../out/B116}
SRC=$ROOT/BSD/usr.bin/nc/nc.c
PROBE=$ROOT/tools/tests/B116-nc-probe.sh
GOLDEN=$ROOT/tools/tests/B116-nc-golden.txt
PROBE115=$ROOT/tools/tests/B115-nc-probe.sh
GOLDEN115=$ROOT/tools/tests/B115-nc-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/nc-build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B116-nc-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B116-nc-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK -I$SDK/System/Library/Frameworks/System.framework/PrivateHeaders"
$CC $TCFLAGS -o "$OUT/nc" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B116-nc-build: FAIL cross build nc (log $LOG)" >&2; exit 1; }
file "$OUT/nc" | grep -q arm64 || {
	echo "B116-nc-build: FAIL nc not arm64" >&2; exit 1; }

NC=/usr/bin/nc sh "$PROBE" gen > "$OUT/host1.txt" 2>&1
NC=/usr/bin/nc sh "$PROBE" gen > "$OUT/host2.txt" 2>&1
if ! diff -u "$OUT/host1.txt" "$OUT/host2.txt" > "$OUT/host.diff"; then
	echo "B116-nc-build: FAIL host output not deterministic" >&2
	head -40 "$OUT/host.diff" >&2
	exit 1
fi
if [ "${B116_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/host1.txt" > "$OUT/golden.diff"; then
	echo "B116-nc-build: FAIL host output differs from committed golden" >&2
	head -40 "$OUT/golden.diff" >&2
	exit 1
fi

NC=$OUT/nc B116_NC_GOLDEN=$GOLDEN sh "$PROBE" check \
	> "$OUT/host-check.txt" 2>&1 || {
	echo "B116-nc-build: FAIL built nc differs from host golden" >&2
	head -80 "$OUT/host-check.txt" >&2
	exit 1
}
NC=$OUT/nc B115_NC_GOLDEN=$GOLDEN115 sh "$PROBE115" check \
	> "$OUT/host-check115.txt" 2>&1 || {
	echo "B116-nc-build: FAIL built nc regressed B115 golden" >&2
	head -80 "$OUT/host-check115.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B116-nc-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B116 %s B116-nc-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/bin" "$SYSROOT/usr/local/bin" \
    "$SYSROOT/usr/local/share/B116" "$SYSROOT/usr/local/share/B115"
cp -f "$OUT/nc" "$SYSROOT/usr/bin/nc"
chmod 755 "$SYSROOT/usr/bin/nc"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B116-nc-probe"
chmod 755 "$SYSROOT/usr/local/bin/B116-nc-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B116/B116-nc-golden.txt"
cp -f "$PROBE115" "$SYSROOT/usr/local/bin/B115-nc-probe"
chmod 755 "$SYSROOT/usr/local/bin/B115-nc-probe"
cp -f "$GOLDEN115" "$SYSROOT/usr/local/share/B115/B115-nc-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B116-nc-build: PASS host golden $(grep -c . "$GOLDEN") lines, B115 golden kept"
for f in usr/bin/nc usr/local/bin/B116-nc-probe \
    usr/local/share/B116/B116-nc-golden.txt usr/local/bin/B115-nc-probe \
    usr/local/share/B115/B115-nc-golden.txt; do
	printf 'B116-nc-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
