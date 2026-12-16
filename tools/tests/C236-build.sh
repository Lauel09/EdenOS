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
[ -n "$BASE" ] || { echo "C236-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=${C236_SYSROOT:-$BASE/sysroot-C236}
COORD=${C236_COORD:-$BASE/../coord}
OUT=${C236_OUT:-$BASE/../out/C236}
PROBES="${C236_PROBES:-survey}"
LIBS="-liconv -lutil"
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probes()
{
	for p in $PROBES; do
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-fno-builtin -fstack-protector-all \
			-o "$OUT/host/C236-$p" "tools/tests/C236-$p.c" $LIBS
		xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
			-Wno-deprecated-non-prototype \
			-fno-builtin -fstack-protector-all \
			-arch arm64 -mmacosx-version-min=26.0 \
			-o "$OUT/guest/C236-$p" "tools/tests/C236-$p.c" $LIBS
	done
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C236-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C236 %s C236-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probes
	;;
--golden)
	build_probes
	for p in $PROBES; do
		"$OUT/host/C236-$p" > "$OUT/$p.g1.txt" 2>/dev/null < /dev/null
		"$OUT/host/C236-$p" > "$OUT/$p.g2.txt" 2>/dev/null < /dev/null
		diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" >/dev/null || {
			echo "C236-build: FAIL $p host output not deterministic" >&2
			diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" | head -20 >&2
			exit 1
		}
		cp -f "$OUT/$p.g1.txt" "tools/tests/C236-$p.host.txt"
		shasum -a 256 "tools/tests/C236-$p.host.txt"
	done
	;;
--check-host)
	build_probes
	for p in $PROBES; do
		"$OUT/host/C236-$p" --check "tools/tests/C236-$p.host.txt" < /dev/null
	done
	;;
--stage)
	lock
	for p in $PROBES; do
		mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C236"
		cp -f "$OUT/guest/C236-$p" "$SYSROOT/usr/local/bin/C236-$p"
		cp -f "tools/tests/C236-$p.host.txt" "$SYSROOT/usr/local/share/C236/C236-$p.host.txt"
		shasum -a 256 "$SYSROOT/usr/local/bin/C236-$p" \
			"$SYSROOT/usr/local/share/C236/C236-$p.host.txt"
	done
	;;
*)
	echo "usage: C236-build.sh --build|--golden|--check-host|--stage" >&2
	exit 5
	;;
esac
echo "C236-build: PASS"
