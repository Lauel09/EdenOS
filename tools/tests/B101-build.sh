#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B101}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B101}
SRC=$ROOT/BSD/usr.sbin/traceroute/traceroute.c
SRC6=$ROOT/BSD/usr.sbin/traceroute6/traceroute6.c
PROBE=$ROOT/tools/tests/B101-traceroute-probe.sh
GOLDEN=$ROOT/tools/tests/B101-traceroute-golden.txt
PROBE6=$ROOT/tools/tests/B101-traceroute6-probe.sh
GOLDEN6=$ROOT/tools/tests/B101-traceroute6-golden.txt
PROBE95=$ROOT/tools/tests/B95-traceroute-probe.sh
GOLDEN95=$ROOT/tools/tests/B95-traceroute-golden.txt
PROBE956=$ROOT/tools/tests/B95-traceroute6-probe.sh
GOLDEN956=$ROOT/tools/tests/B95-traceroute6-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B101-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B101-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

TRACEROUTE=/usr/sbin/traceroute sh "$PROBE" gen > "$OUT/tr-host1.txt" 2>&1
TRACEROUTE=/usr/sbin/traceroute sh "$PROBE" gen > "$OUT/tr-host2.txt" 2>&1
if ! diff -u "$OUT/tr-host1.txt" "$OUT/tr-host2.txt" > "$OUT/tr-host.diff"; then
	echo "B101-build: FAIL host traceroute output not deterministic" >&2
	head -40 "$OUT/tr-host.diff" >&2
	exit 1
fi
if [ "${B101_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/tr-host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/tr-host1.txt" > "$OUT/tr-golden.diff"; then
	echo "B101-build: FAIL host traceroute differs from committed golden" >&2
	head -40 "$OUT/tr-golden.diff" >&2
	exit 1
fi

TRACEROUTE6=/usr/sbin/traceroute6 sh "$PROBE6" gen > "$OUT/tr6-host1.txt" 2>&1
TRACEROUTE6=/usr/sbin/traceroute6 sh "$PROBE6" gen > "$OUT/tr6-host2.txt" 2>&1
if ! diff -u "$OUT/tr6-host1.txt" "$OUT/tr6-host2.txt" > "$OUT/tr6-host.diff"; then
	echo "B101-build: FAIL host traceroute6 output not deterministic" >&2
	head -40 "$OUT/tr6-host.diff" >&2
	exit 1
fi
if [ "${B101_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN6" ]; then
	cp "$OUT/tr6-host1.txt" "$GOLDEN6"
fi
if ! diff -u "$GOLDEN6" "$OUT/tr6-host1.txt" > "$OUT/tr6-golden.diff"; then
	echo "B101-build: FAIL host traceroute6 differs from committed golden" >&2
	head -40 "$OUT/tr6-golden.diff" >&2
	exit 1
fi

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK"
$CC $TCFLAGS -o "$OUT/traceroute" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B101-build: FAIL cross build traceroute (log $LOG)" >&2; exit 1; }
$CC $TCFLAGS -o "$OUT/traceroute6" "$SRC6" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B101-build: FAIL cross build traceroute6 (log $LOG)" >&2; exit 1; }
file "$OUT/traceroute" | grep -q arm64 || {
	echo "B101-build: FAIL traceroute not arm64" >&2; exit 1; }
file "$OUT/traceroute6" | grep -q arm64 || {
	echo "B101-build: FAIL traceroute6 not arm64" >&2; exit 1; }

TRACEROUTE=$OUT/traceroute B101_TR_GOLDEN=$GOLDEN sh "$PROBE" \
    > "$OUT/tr-mine.txt" 2>&1 || {
	echo "B101-build: FAIL built traceroute differs from host golden" >&2
	head -60 "$OUT/tr-mine.txt" >&2
	exit 1
}
TRACEROUTE6=$OUT/traceroute6 B101_TR6_GOLDEN=$GOLDEN6 sh "$PROBE6" \
    > "$OUT/tr6-mine.txt" 2>&1 || {
	echo "B101-build: FAIL built traceroute6 differs from host golden" >&2
	head -60 "$OUT/tr6-mine.txt" >&2
	exit 1
}
TRACEROUTE=$OUT/traceroute B95_TR_GOLDEN=$GOLDEN95 sh "$PROBE95" \
    > "$OUT/tr95-mine.txt" 2>&1 || {
	echo "B101-build: FAIL B95 traceroute regression differs" >&2
	head -60 "$OUT/tr95-mine.txt" >&2
	exit 1
}
TRACEROUTE6=$OUT/traceroute6 B95_TR6_GOLDEN=$GOLDEN956 sh "$PROBE956" \
    > "$OUT/tr695-mine.txt" 2>&1 || {
	echo "B101-build: FAIL B95 traceroute6 regression differs" >&2
	head -60 "$OUT/tr695-mine.txt" >&2
	exit 1
}

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B101-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B101 %s B101-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" \
	"$SYSROOT/usr/local/share/B101" "$SYSROOT/usr/local/share/B95"
cp -f "$OUT/traceroute" "$SYSROOT/usr/sbin/traceroute"
cp -f "$OUT/traceroute6" "$SYSROOT/usr/sbin/traceroute6"
chmod 755 "$SYSROOT/usr/sbin/traceroute" "$SYSROOT/usr/sbin/traceroute6"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B101-traceroute-probe"
cp -f "$PROBE6" "$SYSROOT/usr/local/bin/B101-traceroute6-probe"
cp -f "$PROBE95" "$SYSROOT/usr/local/bin/B95-traceroute-probe"
cp -f "$PROBE956" "$SYSROOT/usr/local/bin/B95-traceroute6-probe"
chmod 755 "$SYSROOT/usr/local/bin/B101-traceroute-probe" \
	"$SYSROOT/usr/local/bin/B101-traceroute6-probe" \
	"$SYSROOT/usr/local/bin/B95-traceroute-probe" \
	"$SYSROOT/usr/local/bin/B95-traceroute6-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B101/B101-traceroute-golden.txt"
cp -f "$GOLDEN6" "$SYSROOT/usr/local/share/B101/B101-traceroute6-golden.txt"
cp -f "$GOLDEN95" "$SYSROOT/usr/local/share/B95/B95-traceroute-golden.txt"
cp -f "$GOLDEN956" "$SYSROOT/usr/local/share/B95/B95-traceroute6-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B101-build: PASS traceroute golden $(grep -c . "$GOLDEN") lines, traceroute6 golden $(grep -c . "$GOLDEN6") lines, B95 regression PASS"
for f in usr/sbin/traceroute usr/sbin/traceroute6 \
    usr/local/bin/B101-traceroute-probe usr/local/bin/B101-traceroute6-probe \
    usr/local/share/B101/B101-traceroute-golden.txt \
    usr/local/share/B101/B101-traceroute6-golden.txt \
    usr/local/bin/B95-traceroute-probe usr/local/bin/B95-traceroute6-probe \
    usr/local/share/B95/B95-traceroute-golden.txt \
    usr/local/share/B95/B95-traceroute6-golden.txt; do
	printf 'B101-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
