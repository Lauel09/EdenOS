#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
	if [ -d "$cand/Developer/Platforms/ravynOS.platform/Developer/SDKs" ]; then
		BASE=$(CDPATH= cd -- "$cand" && pwd -P)
		break
	fi
done
[ -n "$BASE" ] || { echo "C249-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=${C249_SYSROOT:-$BASE/sysroot-C249}
COORD=${C249_COORD:-$BASE/../coord}
OUT=${C249_OUT:-$BASE/../out/C249}
PROBES="${C249_PROBES:-survey}"
LIBS="-liconv -lutil"
mkdir -p "$OUT/host" "$OUT/guest" "$OUT/inc"
cd "$ROOT" || exit 1

gen_inc()
{
	src=$1
	out=$2
	tag=$3
	awk -v tag="$tag" '/^main\(int argc, char \*\*argv\)$/ {
		print tag "(int argc, char **argv)"; next
	     }
	     { print }' "tools/tests/$src" > "$out"
	grep -q "^$tag(int argc, char \*\*argv)$" "$out" || {
		echo "C249-build: FAIL $src main not renamed" >&2
		exit 1
	}
}

build_probes()
{
	gen_inc C236-survey.c "$OUT/inc/C236-survey-inc.c" c236_unused_main
	gen_inc C239-survey.c "$OUT/inc/C239-survey-inc.c" c239_unused_main
	for p in $PROBES; do
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-I"$OUT/inc" -I"$ROOT/tools/tests" \
			-fno-builtin -fstack-protector-all \
			-o "$OUT/host/C249-$p" "tools/tests/C249-$p.c" $LIBS
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-I"$OUT/inc" -I"$ROOT/tools/tests" \
			-fno-builtin -fstack-protector-all \
			-arch arm64 -mmacosx-version-min=26.0 \
			-o "$OUT/guest/C249-$p" "tools/tests/C249-$p.c" $LIBS
	done
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C249-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C249 %s C249-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probes
	;;
--golden)
	build_probes
	for p in $PROBES; do
		"$OUT/host/C249-$p" > "$OUT/$p.g1.txt" 2>/dev/null < /dev/null
		"$OUT/host/C249-$p" > "$OUT/$p.g2.txt" 2>/dev/null < /dev/null
		diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" >/dev/null || {
			echo "C249-build: FAIL $p host output not deterministic" >&2
			diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" | head -40 >&2
			exit 1
		}
		cp -f "$OUT/$p.g1.txt" "tools/tests/C249-$p.host.txt"
		shasum -a 256 "tools/tests/C249-$p.host.txt"
	done
	;;
--check-host)
	build_probes
	for p in $PROBES; do
		"$OUT/host/C249-$p" --check "tools/tests/C249-$p.host.txt" < /dev/null
	done
	;;
--stage)
	lock
	for p in $PROBES; do
		mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C249"
		cp -f "$OUT/guest/C249-$p" "$SYSROOT/usr/local/bin/C249-$p"
		cp -f "tools/tests/C249-$p.host.txt" "$SYSROOT/usr/local/share/C249/C249-$p.host.txt"
		shasum -a 256 "$SYSROOT/usr/local/bin/C249-$p" \
			"$SYSROOT/usr/local/share/C249/C249-$p.host.txt"
	done
	;;
*)
	echo "usage: C249-build.sh --build|--golden|--check-host|--stage" >&2
	exit 5
	;;
esac
echo "C249-build: PASS"
