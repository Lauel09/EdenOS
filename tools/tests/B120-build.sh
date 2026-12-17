#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B120 build/gate: cross-build the networking CLIs from this worktree,
# pin each new probe's host golden with two identical host runs, check the
# built binaries against it, then stage probes, goldens and binaries into
# $SYSROOT under ../coord/buildlock.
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
SYSROOT=${SYSROOT:-$BUILD/sysroot-B120}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang
OUT=${EDEN_OUT:-$ROOT/out/B120}
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B120-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B120-build: SKIP toolchain missing at $CC" >&2; exit 2; }
[ -n "$COORD" ] || { echo "B120-build: FAIL no coord directory" >&2; exit 1; }
: > "$LOG"

F="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK -I$SDK/System/Library/Frameworks/System.framework/PrivateHeaders"
L="-L$SDK/usr/lib -L$SDK/usr/lib/system -lSystem"

build() { # $1 name, $2 extra cflags, rest sources
	name=$1; extra=$2; shift 2
	$CC $extra $F -o "$OUT/$name" "$@" $L >>"$LOG" 2>&1 || {
		echo "B120-build: FAIL cross build $name (log $LOG)" >&2; exit 1; }
	file "$OUT/$name" | grep -q arm64 || {
		echo "B120-build: FAIL $name not arm64" >&2; exit 1; }
}

build ifconfig "" "$ROOT/BSD/usr.sbin/ifconfig/ifconfig.c"
build netstat "" "$ROOT/BSD/usr.sbin/netstat/netstat.c"
build route "" "$ROOT/BSD/sbin/route/route.c"
build traceroute "" "$ROOT/BSD/usr.sbin/traceroute/traceroute.c"
build host "-I$ROOT/BSD/usr.bin/host -lresolv" "$ROOT/BSD/usr.bin/host/host.c"
build ping "-DINET -DINET6 -I$ROOT/BSD/sbin/ping/compat -lm" \
	"$ROOT/BSD/sbin/ping/main.c" "$ROOT/BSD/sbin/ping/ping.c" \
	"$ROOT/BSD/sbin/ping/ping6.c" "$ROOT/BSD/sbin/ping/utils.c"
cp -f "$OUT/ping" "$OUT/ping6"

gate() { # $1 probe name, $2 host env, $3 built env
	name=$1; henv=$2; benv=$3
	probe=$ROOT/tools/tests/B120-$name-probe.sh
	gold=$ROOT/tools/tests/B120-$name-golden.txt
	eval "env $henv sh \"$probe\" gen" >"$OUT/$name-host1.txt" 2>&1
	eval "env $henv sh \"$probe\" gen" >"$OUT/$name-host2.txt" 2>&1
	if ! diff -u "$OUT/$name-host1.txt" "$OUT/$name-host2.txt" \
	    >"$OUT/$name-host.diff"; then
		echo "B120-build: FAIL $name host output not deterministic" >&2
		head -40 "$OUT/$name-host.diff" >&2
		exit 1
	fi
	if [ "${B120_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$gold" ]; then
		cp "$OUT/$name-host1.txt" "$gold"
	fi
	if ! diff -u "$gold" "$OUT/$name-host1.txt" >"$OUT/$name-golden.diff"; then
		echo "B120-build: FAIL $name host differs from committed golden" >&2
		head -40 "$OUT/$name-golden.diff" >&2
		exit 1
	fi
	eval "env $benv sh \"$probe\"" >"$OUT/$name-check.txt" 2>&1 || {
		echo "B120-build: FAIL $name built binary differs from host golden" >&2
		head -80 "$OUT/$name-check.txt" >&2
		exit 1
	}
	echo "B120-build: $name PASS $(tail -1 "$OUT/$name-check.txt")"
}

gate ifconfig "IFCONFIG=/sbin/ifconfig" "IFCONFIG=$OUT/ifconfig"
gate netstat "NETSTAT=/usr/sbin/netstat" "NETSTAT=$OUT/netstat"
gate route "ROUTE=/sbin/route" "ROUTE=$OUT/route"
gate traceroute "TRACEROUTE=/usr/sbin/traceroute" "TRACEROUTE=$OUT/traceroute"
gate host "HOST=/usr/bin/host" "HOST=$OUT/host"
gate ping "PING=/sbin/ping PING6=/sbin/ping6" "PING=$OUT/ping PING6=$OUT/ping6"

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B120-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B120 %s B120-build\n' "$$" > "$COORD/buildlock/owner"

stage() { # $1 source, $2 sysroot path
	mkdir -p "$SYSROOT/$(dirname "$2")"
	cp -f "$1" "$SYSROOT/$2"
	chmod 755 "$SYSROOT/$2"
}

for t in ifconfig netstat route traceroute; do
	stage "$OUT/$t" "usr/sbin/$t"
done
stage "$OUT/ping" sbin/ping
stage "$OUT/ping6" sbin/ping6
stage "$OUT/host" usr/bin/host
for p in ifconfig netstat route traceroute ping host; do
	stage "$ROOT/tools/tests/B120-$p-probe.sh" "usr/local/bin/B120-$p-probe"
	stage "$ROOT/tools/tests/B120-$p-golden.txt" "usr/local/share/B120/B120-$p-golden.txt"
done

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

for f in usr/sbin/ifconfig usr/sbin/netstat usr/sbin/route usr/sbin/traceroute \
    sbin/ping sbin/ping6 usr/bin/host \
    usr/local/bin/B120-ifconfig-probe usr/local/bin/B120-netstat-probe \
    usr/local/bin/B120-route-probe usr/local/bin/B120-traceroute-probe \
    usr/local/bin/B120-ping-probe usr/local/bin/B120-host-probe \
    usr/local/share/B120/B120-ifconfig-golden.txt \
    usr/local/share/B120/B120-netstat-golden.txt \
    usr/local/share/B120/B120-route-golden.txt \
    usr/local/share/B120/B120-traceroute-golden.txt \
    usr/local/share/B120/B120-ping-golden.txt \
    usr/local/share/B120/B120-host-golden.txt; do
	printf 'B120-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
