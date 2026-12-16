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
[ -n "$BASE" ] || { echo "C239-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=${C239_SYSROOT:-$BASE/sysroot-C239}
COORD=${C239_COORD:-$BASE/../coord}
OUT=${C239_OUT:-$BASE/../out/C239}
PROBES="${C239_PROBES:-survey}"
LIBS="-liconv -lutil"
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

gen_inc()
{
	awk '/^main\(int argc, char \*\*argv\)$/ {
		print "c236_unused_main(int argc, char **argv)"; next
	     }
	     { print }' tools/tests/C236-survey.c > "$OUT/C236-survey-inc.c"
	grep -q '^c236_unused_main(int argc, char \*\*argv)$' "$OUT/C236-survey-inc.c" || {
		echo "C239-build: FAIL C236 main not renamed" >&2
		exit 1
	}
}

build_probes()
{
	gen_inc
	for p in $PROBES; do
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-I"$OUT" -I"$ROOT/tools/tests" \
			-fno-builtin -fstack-protector-all \
			-o "$OUT/host/C239-$p" "tools/tests/C239-$p.c" $LIBS
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-I"$OUT" -I"$ROOT/tools/tests" \
			-fno-builtin -fstack-protector-all \
			-arch arm64 -mmacosx-version-min=26.0 \
			-o "$OUT/guest/C239-$p" "tools/tests/C239-$p.c" $LIBS
	done
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C239-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C239 %s C239-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probes
	;;
--golden)
	build_probes
	for p in $PROBES; do
		"$OUT/host/C239-$p" > "$OUT/$p.g1.txt" 2>/dev/null < /dev/null
		"$OUT/host/C239-$p" > "$OUT/$p.g2.txt" 2>/dev/null < /dev/null
		diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" >/dev/null || {
			echo "C239-build: FAIL $p host output not deterministic" >&2
			diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" | head -40 >&2
			exit 1
		}
		cp -f "$OUT/$p.g1.txt" "tools/tests/C239-$p.host.txt"
		shasum -a 256 "tools/tests/C239-$p.host.txt"
	done
	;;
--check-host)
	build_probes
	for p in $PROBES; do
		"$OUT/host/C239-$p" --check "tools/tests/C239-$p.host.txt" < /dev/null
	done
	;;
--stage)
	lock
	for p in $PROBES; do
		mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C239"
		cp -f "$OUT/guest/C239-$p" "$SYSROOT/usr/local/bin/C239-$p"
		cp -f "tools/tests/C239-$p.host.txt" "$SYSROOT/usr/local/share/C239/C239-$p.host.txt"
		shasum -a 256 "$SYSROOT/usr/local/bin/C239-$p" \
			"$SYSROOT/usr/local/share/C239/C239-$p.host.txt"
	done
	;;
*)
	echo "usage: C239-build.sh --build|--golden|--check-host|--stage" >&2
	exit 5
	;;
esac
echo "C239-build: PASS"
