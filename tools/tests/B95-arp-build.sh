#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-$MAIN/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-B95}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
PRIV=$SDK/System/Library/Frameworks/System.framework/PrivateHeaders
COORD=$MAIN/../coord
OUT=${EDEN_OUT:-$ROOT/out/B95}
SRC=$ROOT/BSD/usr.sbin/arp/arp.c
PROBE=$ROOT/tools/tests/B95-arp-probe.sh
GOLDEN=$ROOT/tools/tests/B95-arp-golden.txt
CC=$TC/usr/bin/clang
LOG=$OUT/arp-build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B95-arp-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B95-arp-build: SKIP toolchain missing at $CC" >&2; exit 2; }
: > "$LOG"

ARP=/usr/sbin/arp sh "$PROBE" gen > "$OUT/arp-host1.txt" 2>&1
ARP=/usr/sbin/arp sh "$PROBE" gen > "$OUT/arp-host2.txt" 2>&1
if ! diff -u "$OUT/arp-host1.txt" "$OUT/arp-host2.txt" > "$OUT/arp-host.diff"; then
	echo "B95-arp-build: FAIL host output not deterministic" >&2
	cat "$OUT/arp-host.diff" >&2
	exit 1
fi
if [ "${B95_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$GOLDEN" ]; then
	cp "$OUT/arp-host1.txt" "$GOLDEN"
fi
if ! diff -u "$GOLDEN" "$OUT/arp-host1.txt" > "$OUT/arp-golden.diff"; then
	echo "B95-arp-build: FAIL host output differs from committed golden" >&2
	cat "$OUT/arp-golden.diff" >&2
	exit 1
fi

TCFLAGS="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK"
$CC $TCFLAGS -I"$PRIV" -o "$OUT/arp" "$SRC" \
	-L"$SDK/usr/lib" -L"$SDK/usr/lib/system" -lSystem >>"$LOG" 2>&1 || {
	echo "B95-arp-build: FAIL cross build (log $LOG)" >&2; exit 1; }
file "$OUT/arp" | grep -q arm64 || {
	echo "B95-arp-build: FAIL arp not arm64" >&2; exit 1; }

ARP=$OUT/arp sh "$PROBE" > "$OUT/arp-mine-probe.txt" 2>&1 || {
	echo "B95-arp-build: FAIL built arp differs from host arp" >&2
	cat "$OUT/arp-mine-probe.txt" >&2
	exit 1
}

# live tables: exact host-vs-mine diff, expire columns normalized
norml() {
	awk 'NR == 1 { print; next }
	    { print substr($0, 1, 42) "T" substr($0, 62) }' "$1"
}
for opt in "-n -a" "-n -l -a" "-n -x -l -a"; do
	try=0
	while :; do
		/usr/sbin/arp $opt > "$OUT/arp-h1.txt" 2>&1
		/usr/sbin/arp $opt > "$OUT/arp-h2.txt" 2>&1
		norml "$OUT/arp-h1.txt" > "$OUT/arp-h.txt"
		norml "$OUT/arp-h2.txt" > "$OUT/arp-h2n.txt"
		diff -q "$OUT/arp-h.txt" "$OUT/arp-h2n.txt" >/dev/null || {
			try=$((try+1)); continue; }
		"$OUT/arp" $opt > "$OUT/arp-m.txt" 2>&1
		norml "$OUT/arp-m.txt" > "$OUT/arp-mn.txt"
		if ! diff -u "$OUT/arp-h.txt" "$OUT/arp-mn.txt" > "$OUT/arp-live.diff"; then
			try=$((try+1))
			[ $try -lt 3 ] && continue
			echo "B95-arp-build: FAIL arp $opt differs from host arp" >&2
			head -20 "$OUT/arp-live.diff" >&2
			exit 1
		fi
		break
	done
done

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B95-arp-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B95 %s B95-arp-build\n' "$$" > "$COORD/buildlock/owner"

mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B95"
cp -f "$OUT/arp" "$SYSROOT/usr/sbin/arp"
chmod 755 "$SYSROOT/usr/sbin/arp"
cp -f "$PROBE" "$SYSROOT/usr/local/bin/B95-arp-probe"
chmod 755 "$SYSROOT/usr/local/bin/B95-arp-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/B95/B95-arp-golden.txt"

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

echo "B95-arp-build: PASS host golden $(grep -c . "$GOLDEN") lines"
for f in usr/sbin/arp usr/local/bin/B95-arp-probe \
    usr/local/share/B95/B95-arp-golden.txt; do
	printf 'B95-arp-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
