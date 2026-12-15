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
[ -n "$BASE" ] || { echo "C126-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C126
COORD=$BASE/../coord
OUT=${C126_OUT:-$ROOT/out/C126}
PROBE=infoprobe
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probes()
{
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
		-o "$OUT/host/C126-$PROBE" "tools/tests/C126-$PROBE.c"
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
		-arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/C126-$PROBE" "tools/tests/C126-$PROBE.c"
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
		-arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/C56-probe" "tools/tests/C56-probe.c"
	xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations -Wno-pointer-sign \
		-arch arm64 -mmacosx-version-min=26.0 \
		-o "$OUT/guest/C50-probe" "tools/tests/C50-probe.c"
}

lock()
{
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "C126-build: FAIL buildlock busy >900s" >&2; exit 1; }
		sleep 2
	done
	trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
	printf 'C126 %s C126-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
	build_probes
	;;
--golden)
	build_probes
	"$OUT/host/C126-$PROBE" 2>/dev/null < /dev/null | grep -v '^\[end\] lines=' > "$OUT/$PROBE.g1.txt"
	"$OUT/host/C126-$PROBE" 2>/dev/null < /dev/null | grep -v '^\[end\] lines=' > "$OUT/$PROBE.g2.txt"
	diff -u "$OUT/$PROBE.g1.txt" "$OUT/$PROBE.g2.txt" >/dev/null || {
		echo "C126-build: FAIL host output not deterministic" >&2
		diff -u "$OUT/$PROBE.g1.txt" "$OUT/$PROBE.g2.txt" | head -20 >&2
		exit 1
	}
	cp -f "$OUT/$PROBE.g1.txt" "tools/tests/C126-$PROBE.host.txt"
	shasum -a 256 "tools/tests/C126-$PROBE.host.txt"
	;;
--check-host)
	build_probes
	"$OUT/host/C126-$PROBE" --check "tools/tests/C126-$PROBE.host.txt" < /dev/null
	;;
--stage)
	lock
	mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C126" \
		"$SYSROOT/usr/local/share/C56" "$SYSROOT/usr/local/share/C50"
	cp -f "$OUT/guest/C126-$PROBE" "$SYSROOT/usr/local/bin/C126-$PROBE"
	cp -f "tools/tests/C126-$PROBE.host.txt" "$SYSROOT/usr/local/share/C126/C126-$PROBE.host.txt"
	cp -f "$OUT/guest/C56-probe" "$SYSROOT/usr/local/bin/C56-probe"
	cp -f "tools/tests/C56-probe.host.txt" "$SYSROOT/usr/local/share/C56/C56-probe.host.txt"
	cp -f "$OUT/guest/C50-probe" "$SYSROOT/usr/local/bin/C50-probe"
	cp -f "tools/tests/C50-probe.host.txt" "$SYSROOT/usr/local/share/C50/C50-probe.host.txt"
	shasum -a 256 "$SYSROOT/usr/local/bin/C126-$PROBE" \
		"$SYSROOT/usr/local/share/C126/C126-$PROBE.host.txt" \
		"$SYSROOT/usr/local/bin/C56-probe" \
		"$SYSROOT/usr/local/share/C56/C56-probe.host.txt" \
		"$SYSROOT/usr/local/bin/C50-probe" \
		"$SYSROOT/usr/local/share/C50/C50-probe.host.txt"
	;;
esac
echo "C126-build: PASS"
