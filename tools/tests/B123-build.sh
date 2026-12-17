#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B123 build/gate/stage for the nc option-value probe. Also re-runs the
# B115/B116 nc gates against the rebuilt nc on the host before staging.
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
SYSROOT=${SYSROOT:-$BUILD/sysroot-B123}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang
OUT=${EDEN_OUT:-$ROOT/out/B123}
LOG=$OUT/build.log

mkdir -p "$OUT"
[ -d "$SDK" ] || { echo "B123-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$CC" ] || { echo "B123-build: SKIP toolchain missing at $CC" >&2; exit 2; }
[ -n "$COORD" ] || { echo "B123-build: FAIL no coord directory" >&2; exit 1; }
: > "$LOG"

F="-w -O2 --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 --sysroot=$SDK -I$SDK/System/Library/Frameworks/System.framework/PrivateHeaders"
L="-L$SDK/usr/lib -L$SDK/usr/lib/system -lSystem"

build() { # $1 name, $2 extra cflags, rest sources
	name=$1; extra=$2; shift 2
	$CC $extra $F -o "$OUT/$name" "$@" $L >>"$LOG" 2>&1 || {
		echo "B123-build: FAIL cross build $name (log $LOG)" >&2; exit 1; }
	file "$OUT/$name" | grep -q arm64 || {
		echo "B123-build: FAIL $name not arm64" >&2; exit 1; }
}

build nc "" "$ROOT/BSD/usr.bin/nc/nc.c"

gate() { # $1 probe name, $2 host env, $3 built env
	name=$1; henv=$2; benv=$3
	probe=$ROOT/tools/tests/B123-$name-probe.sh
	gold=$ROOT/tools/tests/B123-$name-golden.txt
	eval "env $henv sh \"$probe\" gen" >"$OUT/$name-host1.txt" 2>&1
	eval "env $henv sh \"$probe\" gen" >"$OUT/$name-host2.txt" 2>&1
	if ! diff -u "$OUT/$name-host1.txt" "$OUT/$name-host2.txt" \
	    >"$OUT/$name-host.diff"; then
		echo "B123-build: FAIL $name host output not deterministic" >&2
		head -40 "$OUT/$name-host.diff" >&2
		exit 1
	fi
	if [ "${B123_UPDATE_GOLDEN:-0}" = 1 ] || [ ! -f "$gold" ]; then
		cp "$OUT/$name-host1.txt" "$gold"
	fi
	if ! diff -u "$gold" "$OUT/$name-host1.txt" >"$OUT/$name-golden.diff"; then
		echo "B123-build: FAIL $name host differs from committed golden" >&2
		head -40 "$OUT/$name-golden.diff" >&2
		exit 1
	fi
	eval "env $benv sh \"$probe\"" >"$OUT/$name-check.txt" 2>&1 || {
		echo "B123-build: FAIL $name built binary differs from host golden" >&2
		head -80 "$OUT/$name-check.txt" >&2
		exit 1
	}
	echo "B123-build: $name PASS $(tail -1 "$OUT/$name-check.txt")"
}

gate nc "NC=/usr/bin/nc" "NC=$OUT/nc"

# The nc gates of B115/B116 must stay green with the rebuilt binary.
for p in B115-nc B116-nc; do
	if env NC=$OUT/nc sh "$ROOT/tools/tests/$p-probe.sh" \
	    >"$OUT/$p-check.txt" 2>&1; then
		echo "B123-build: $p PASS $(tail -1 "$OUT/$p-check.txt")"
	else
		echo "B123-build: FAIL $p regressed (log $OUT/$p-check.txt)" >&2
		tail -20 "$OUT/$p-check.txt" >&2
		exit 1
	fi
done

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
	[ "$(date +%s)" -lt "$deadline" ] || {
		echo "B123-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
		exit 1; }
	sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'B123 %s B123-build\n' "$$" > "$COORD/buildlock/owner"

stage() { # $1 source, $2 sysroot path
	mkdir -p "$SYSROOT/$(dirname "$2")"
	cp -f "$1" "$SYSROOT/$2"
	chmod 755 "$SYSROOT/$2"
}

stage "$OUT/nc" usr/bin/nc
stage "$ROOT/tools/tests/B123-nc-probe.sh" usr/local/bin/B123-nc-probe
stage "$ROOT/tools/tests/B123-nc-golden.txt" usr/local/share/B123/B123-nc-golden.txt

rm -rf "$COORD/buildlock"
trap - EXIT INT TERM

for f in usr/bin/nc usr/local/bin/B123-nc-probe \
    usr/local/share/B123/B123-nc-golden.txt; do
	printf 'B123-build: staged %s sha=%s\n' "$f" \
		"$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
