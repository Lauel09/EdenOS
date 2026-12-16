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
[ -n "$BASE" ] || { echo "C278-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=${C278_SYSROOT:-$BASE/sysroot-C278}
COORD=${C278_COORD:-$BASE/../coord}
OUT=${C278_OUT:-$BASE/../out/C278}
PROBES="${C278_PROBES:-survey}"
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
		echo "C278-build: FAIL $src main not renamed" >&2
		exit 1
	}
}

build_probes()
{
	gen_inc C236-survey.c "$OUT/inc/C236-survey-inc.c" c236_unused_main
	gen_inc C239-survey.c "$OUT/inc/C239-survey-inc.c" c239_unused_main
	gen_inc C249-survey.c "$OUT/inc/C249-survey-inc.c" c249_unused_main
	gen_inc C256-survey.c "$OUT/inc/C256-survey-inc.c" c256_unused_main
	gen_inc C261-survey.c "$OUT/inc/C261-survey-inc.c" c261_unused_main
	gen_inc C265-survey.c "$OUT/inc/C265-survey-inc.c" c265_unused_main
	gen_inc C271-survey.c "$OUT/inc/C271-survey-inc.c" c271_unused_main
	for p in $PROBES; do
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-I"$OUT/inc" -I"$ROOT/tools/tests" \
			-fno-builtin -fstack-protector-all \
			-o "$OUT/host/C278-$p" "tools/tests/C278-$p.c" $LIBS
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-I"$OUT/inc" -I"$ROOT/tools/tests" \
			-fno-builtin -fstack-protector-all \
			-arch arm64 -mmacosx-version-min=26.0 \
			-o "$OUT/guest/C278-$p" "tools/tests/C278-$p.c" $LIBS
	done
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C278-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C278 %s C278-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probes
	;;
--golden)
	build_probes
	rm -rf "$OUT/run"
	mkdir -p "$OUT/run"
	for p in $PROBES; do
		(cd "$OUT/run" && "$OUT/host/C278-$p") > "$OUT/$p.g1.txt" 2>/dev/null < /dev/null
		(cd "$OUT/run" && "$OUT/host/C278-$p") > "$OUT/$p.g2.txt" 2>/dev/null < /dev/null
		diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" >/dev/null || {
			echo "C278-build: FAIL $p host output not deterministic" >&2
			diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" | head -40 >&2
			exit 1
		}
		cp -f "$OUT/$p.g1.txt" "tools/tests/C278-$p.host.txt"
		shasum -a 256 "tools/tests/C278-$p.host.txt"
	done
	;;
--check-host)
	build_probes
	rm -rf "$OUT/run"
	mkdir -p "$OUT/run"
	for p in $PROBES; do
		(cd "$OUT/run" && "$OUT/host/C278-$p" --check "$ROOT/tools/tests/C278-$p.host.txt") < /dev/null
	done
	;;
--stage)
	lock
	for p in $PROBES; do
		mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C278"
		cp -f "$OUT/guest/C278-$p" "$SYSROOT/usr/local/bin/C278-$p"
		cp -f "tools/tests/C278-$p.host.txt" "$SYSROOT/usr/local/share/C278/C278-$p.host.txt"
		shasum -a 256 "$SYSROOT/usr/local/bin/C278-$p" \
			"$SYSROOT/usr/local/share/C278/C278-$p.host.txt"
	done
	;;
*)
	echo "usage: C278-build.sh --build|--golden|--check-host|--stage" >&2
	exit 5
	;;
esac
echo "C278-build: PASS"
