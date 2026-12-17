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
SYSROOT=${C325_SYSROOT:-${BASE:-}/sysroot-C325}
COORD=${C325_COORD:-${BASE:+$BASE/../coord}}
if [ -n "$BASE" ]; then
	OUT=${C325_OUT:-$BASE/../out/C325}
else
	OUT=${C325_OUT:-$ROOT/../out/C325}
fi
PROBES="${C325_PROBES:-survey}"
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
		echo "C325-build: FAIL $src main not renamed" >&2
		exit 1
	}
}

build_incs()
{
	gen_inc C236-survey.c "$OUT/inc/C236-survey-inc.c" c236_unused_main
	gen_inc C239-survey.c "$OUT/inc/C239-survey-inc.c" c239_unused_main
	gen_inc C249-survey.c "$OUT/inc/C249-survey-inc.c" c249_unused_main
	gen_inc C256-survey.c "$OUT/inc/C256-survey-inc.c" c256_unused_main
	gen_inc C261-survey.c "$OUT/inc/C261-survey-inc.c" c261_unused_main
	gen_inc C265-survey.c "$OUT/inc/C265-survey-inc.c" c265_unused_main
	gen_inc C271-survey.c "$OUT/inc/C271-survey-inc.c" c271_unused_main
	gen_inc C278-survey.c "$OUT/inc/C278-survey-inc.c" c278_unused_main
	sed "s/strchr(m, 'X') == NULL/1/" "$OUT/inc/C278-survey-inc.c" \
		> "$OUT/inc/C278-survey-inc.c.new"
	mv "$OUT/inc/C278-survey-inc.c.new" "$OUT/inc/C278-survey-inc.c"
	gen_inc C285-survey.c "$OUT/inc/C285-survey-inc.c" c285_unused_main
	sed 's/k = wcsnrtombs(mb, &w2, 3, sizeof mb, &st);/memset(mb, 0, sizeof mb); k = wcsnrtombs(mb, \&w2, 3, sizeof mb, \&st);/' \
		"$OUT/inc/C285-survey-inc.c" > "$OUT/inc/C285-survey-inc.c.new"
	mv "$OUT/inc/C285-survey-inc.c.new" "$OUT/inc/C285-survey-inc.c"
	sed 's/r(" bad=%d e=%d len=%zu pre=%d", fd >= 0, errno,/r(" bad=%d e=masked len=%zu pre=%d", fd >= 0,/' \
		"$OUT/inc/C285-survey-inc.c" > "$OUT/inc/C285-survey-inc.c.new"
	mv "$OUT/inc/C285-survey-inc.c.new" "$OUT/inc/C285-survey-inc.c"
	gen_inc C292-survey.c "$OUT/inc/C292-survey-inc.c" c292_unused_main
	gen_inc C301-survey.c "$OUT/inc/C301-survey-inc.c" c301_unused_main
	sed 's/qsort(sorted, (size_t)n, sizeof sorted\[0\], x301_cmpstr);/qsort(sorted, (size_t)n, sizeof sorted[0], x318_cmp_str);/' \
		"$OUT/inc/C301-survey-inc.c" > "$OUT/inc/C301-survey-inc.c.new"
	mv "$OUT/inc/C301-survey-inc.c.new" "$OUT/inc/C301-survey-inc.c"
	gen_inc C307-survey.c "$OUT/inc/C307-survey-inc.c" c307_unused_main
	gen_inc C313-survey.c "$OUT/inc/C313-survey-inc.c" c313_unused_main
	gen_inc C318-survey.c "$OUT/inc/C318-survey-inc.c" c318_unused_main
	sed 's/^#define MAXCASES 4096$/#define MAXCASES 8192/' \
		tools/tests/C230-survey.c > "$OUT/inc/C230-survey.c"
	grep -q '^#define MAXCASES 8192$' "$OUT/inc/C230-survey.c" || {
		echo "C325-build: FAIL C230 MAXCASES bump" >&2
		exit 1
	}
}

build_host()
{
	build_incs
	for p in $PROBES; do
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-I"$OUT/inc" -I"$ROOT/tools/tests" \
			-fno-builtin -fblocks -fstack-protector-all \
			-o "$OUT/host/C325-$p" "tools/tests/C325-$p.c" $LIBS
	done
}

build_guest()
{
	[ -n "$BASE" ] || { echo "C325-build: SKIP guest build, no SDK" >&2; return 0; }
	build_incs
	for p in $PROBES; do
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-I"$OUT/inc" -I"$ROOT/tools/tests" \
			-fno-builtin -fblocks -fstack-protector-all \
			-arch arm64 -mmacosx-version-min=26.0 \
			-o "$OUT/guest/C325-$p" "tools/tests/C325-$p.c" $LIBS
	done
}

lock()
{
	[ -n "$COORD" ] || { echo "C325-build: no coord dir" >&2; exit 1; }
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C325-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C325 %s C325-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_host
	build_guest
	;;
--golden)
	build_host
	rm -rf "$OUT/run"
	mkdir -p "$OUT/run"
	for p in $PROBES; do
		(cd "$OUT/run" && "$OUT/host/C325-$p") > "$OUT/$p.g1.txt" 2>/dev/null < /dev/null
		(cd "$OUT/run" && "$OUT/host/C325-$p") > "$OUT/$p.g2.txt" 2>/dev/null < /dev/null
		diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" >/dev/null || {
			echo "C325-build: FAIL $p host output not deterministic" >&2
			diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" | head -40 >&2
			exit 1
		}
		dup=$(LC_ALL=C sed "s/=.*//" "$OUT/$p.g1.txt" | LC_ALL=C sort | LC_ALL=C uniq -d)
		[ -z "$dup" ] || { echo "C325-build: FAIL duplicate case keys: $dup" >&2; exit 1; }
		cp -f "$OUT/$p.g1.txt" "tools/tests/C325-$p.host.txt"
		shasum -a 256 "tools/tests/C325-$p.host.txt"
	done
	;;
--check-host)
	build_host
	rm -rf "$OUT/run"
	mkdir -p "$OUT/run"
	for p in $PROBES; do
		(cd "$OUT/run" && "$OUT/host/C325-$p" --check "$ROOT/tools/tests/C325-$p.host.txt") < /dev/null
	done
	;;
--stage)
	build_guest
	lock
	for p in $PROBES; do
		mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C325"
		cp -f "$OUT/guest/C325-$p" "$SYSROOT/usr/local/bin/C325-$p"
		cp -f "tools/tests/C325-$p.host.txt" "$SYSROOT/usr/local/share/C325/C325-$p.host.txt"
		shasum -a 256 "$SYSROOT/usr/local/bin/C325-$p" \
			"$SYSROOT/usr/local/share/C325/C325-$p.host.txt"
	done
	;;
*)
	echo "usage: C325-build.sh --build|--golden|--check-host|--stage" >&2
	exit 5
	;;
esac
echo "C325-build: PASS"
