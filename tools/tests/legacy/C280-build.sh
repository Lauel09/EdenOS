#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=/Users/ariya/eden-os
SYSROOT=$BASE/build/sysroot-C280
COORD=$BASE/coord
OUT=$BASE/out/C280
PROBE=C280-probe
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probe()
{
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
		-Wno-nonnull -o "$OUT/host/$PROBE" "tools/tests/$PROBE.c"
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
		-Wno-nonnull -arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/$PROBE" "tools/tests/$PROBE.c"
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C280-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C280 %s C280-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probe
	;;
--golden)
	build_probe
	"$OUT/host/$PROBE" > "$OUT/g1.txt" 2>/dev/null
	"$OUT/host/$PROBE" > "$OUT/g2.txt" 2>/dev/null
	diff -u "$OUT/g1.txt" "$OUT/g2.txt" >/dev/null || {
		echo "C280-build: FAIL host output not deterministic" >&2
		diff -u "$OUT/g1.txt" "$OUT/g2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/g1.txt" "tools/tests/$PROBE.host.txt"
	shasum -a 256 "tools/tests/$PROBE.host.txt"
	;;
--check-host)
	build_probe
	"$OUT/host/$PROBE" --check "tools/tests/$PROBE.host.txt"
	;;
--stage)
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C280"
	cp -f "$OUT/guest/$PROBE" "$SYSROOT/usr/local/bin/$PROBE"
	cp -f "tools/tests/$PROBE.host.txt" "$SYSROOT/usr/local/share/C280/$PROBE.host.txt"
	shasum -a 256 "$SYSROOT/usr/local/bin/$PROBE" "$SYSROOT/usr/local/share/C280/$PROBE.host.txt"
	;;
*)
	echo "usage: C280-build.sh --build|--golden|--check-host|--stage" >&2
	exit 2
	;;
esac
echo "C280-build: PASS"
