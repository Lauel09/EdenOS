#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B125 build/gate: cross-build nc, pin each probe family's host golden
# with two identical host runs, check the built nc and the sysroot
# binaries against it, then stage probes, goldens and nc into $SYSROOT
# under the coord buildlock.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
MAIN=$(git -C "$ROOT" worktree list --porcelain | sed -n 's/^worktree //p' | head -1)
BUILD=${EDEN_BUILD:-}
if [ -z "$BUILD" ]; then
	for c in "$MAIN/../../build" "$MAIN/../build"; do
		if [ -d "$c/Developer" ]; then BUILD=$c; break; fi
		if [ -z "$BUILD" ] && [ -d "$c" ]; then BUILD=$c; fi
	done
fi
COORD=${COORD:-}
if [ -z "$COORD" ]; then
	for c in "$MAIN/../coord" "$MAIN/../../coord"; do
		if [ -d "$c" ]; then COORD=$c; break; fi
	done
fi
SYSROOT=${SYSROOT:-$BUILD/sysroot-B125}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang
OUT=${EDEN_OUT:-$ROOT/out/B125}
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B125-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B125-build: SKIP toolchain missing at $CC" >&2; exit 2; }
[ -n "$COORD" ] || { echo "B125-build: FAIL no coord directory" >&2; exit 1; }
: > "$LOG"

F="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK -I$SDK/System/Library/Frameworks/System.framework/PrivateHeaders"
L="-L$SDK/usr/lib -L$SDK/usr/lib/system -lSystem"

build() { # $1 name, $2 extra cflags, rest sources
	name=$1; extra=$2; shift 2
	$CC $extra $F -o "$OUT/$name" "$@" $L >>"$LOG" 2>&1 || {
		echo "B125-build: FAIL cross build $name (log $LOG)" >&2; exit 1; }
	file "$OUT/$name" | grep -q arm64 || {
		echo "B125-build: FAIL $name not arm64" >&2; exit 1; }
}

build nc "" "$ROOT/BSD/usr.bin/nc/nc.c"

gate() { # $1 family, $2 host env, $3 check env
	fam=$1; henv=$2; cenv=$3
	probe=$ROOT/tools/tests/B125-netcli-probe.sh
	gold=$ROOT/tools/tests/B125-$fam-golden.txt
	eval "env $henv sh \"$probe\" $fam gen" >"$OUT/$fam-host1.txt" 2>&1
	eval "env $henv sh \"$probe\" $fam gen" >"$OUT/$fam-host2.txt" 2>&1
	if ! diff -u "$OUT/$fam-host1.txt" "$OUT/$fam-host2.txt" \
	    >"$OUT/$fam-host.diff"; then
		echo "B125-build: FAIL $fam host output not deterministic" >&2
		head -40 "$OUT/$fam-host.diff" >&2
		exit 1
	fi
	if [ "${B125_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$gold" ]; then
		cp "$OUT/$fam-host1.txt" "$gold"
	fi
	if ! diff -u "$gold" "$OUT/$fam-host1.txt" >"$OUT/$fam-golden.diff"; then
		echo "B125-build: FAIL $fam host differs from committed golden" >&2
		head -40 "$OUT/$fam-golden.diff" >&2
		exit 1
	fi
	eval "env $cenv sh \"$probe\" $fam" >"$OUT/$fam-check.txt" 2>&1 || {
		echo "B125-build: FAIL $fam binary differs from host golden" >&2
		head -80 "$OUT/$fam-check.txt" >&2
		exit 1
	}
	echo "B125-build: $fam PASS $(tail -1 "$OUT/$fam-check.txt")"
}

gate netstat "NETSTAT=/usr/sbin/netstat" "NETSTAT=$SYSROOT/usr/sbin/netstat"
gate route "ROUTE=/sbin/route" "ROUTE=$SYSROOT/sbin/route"
gate ifconfig "IFCONFIG=/sbin/ifconfig" "IFCONFIG=$SYSROOT/usr/sbin/ifconfig"
gate host "HOST=/usr/bin/host" "HOST=$SYSROOT/usr/bin/host"
gate arp "ARP=/usr/sbin/arp" "ARP=$SYSROOT/usr/sbin/arp"
gate ping "PING=/sbin/ping" "PING=$SYSROOT/sbin/ping"
gate ping6 "PING6=/sbin/ping6" "PING6=$SYSROOT/sbin/ping6"
gate nc "NC=/usr/bin/nc" "NC=$OUT/nc"
gate traceroute "TRACEROUTE=/usr/sbin/traceroute" "TRACEROUTE=$SYSROOT/usr/sbin/traceroute"

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B125-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B125 %s B125-build\n' "$$" > "$COORD/buildlock/owner"

stage() { # $1 source, $2 sysroot path
	mkdir -p "$SYSROOT/$(dirname "$2")"
	cp -f "$1" "$SYSROOT/$2"
	chmod 755 "$SYSROOT/$2"
}

stage "$OUT/nc" usr/bin/nc
stage "$ROOT/tools/tests/B125-netcli-probe.sh" usr/local/bin/B125-netcli-probe
for fam in netstat route ifconfig host arp ping ping6 nc traceroute; do
	stage "$ROOT/tools/tests/B125-$fam-golden.txt" \
	    "usr/local/share/B125/B125-$fam-golden.txt"
done

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

for f in usr/bin/nc usr/local/bin/B125-netcli-probe \
    usr/local/share/B125/B125-netstat-golden.txt \
    usr/local/share/B125/B125-route-golden.txt \
    usr/local/share/B125/B125-ifconfig-golden.txt \
    usr/local/share/B125/B125-host-golden.txt \
    usr/local/share/B125/B125-arp-golden.txt \
    usr/local/share/B125/B125-ping-golden.txt \
    usr/local/share/B125/B125-ping6-golden.txt \
    usr/local/share/B125/B125-nc-golden.txt \
    usr/local/share/B125/B125-traceroute-golden.txt; do
	printf 'B125-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
