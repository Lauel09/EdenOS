#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C122b: build the runtime-breadth probe (host SDK, arm64), record the host
# golden (three identical runs required) and stage probe + golden into
# sysroot-C122 under the build lock. No libc++ rebuild: the baseline already
# carries the C46 libc++.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -x "$cand/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C122b-build: SKIP no build tree with arm64 toolchain" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C122
COORD=$BASE/../coord
OUT=$BASE/../out/C122b
SRC=$ROOT/tools/tests/C122b-probe.cpp
GOLDEN=$ROOT/tools/tests/C122b-probe.host.txt
mkdir -p "$OUT/bin"
[ -f "$SRC" ] || { echo "C122b-build: FAIL no $SRC" >&2; exit 1; }
echo "C122b-build: probe (host SDK -> same binary host+guest)"
xcrun clang++ -std=c++23 -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -arch arm64 -mmacosx-version-min=26.0 -o "$OUT/bin/C122b-probe" "$SRC"
"$OUT/bin/C122b-probe" > "$OUT/host1.txt" || { echo "C122b-build: FAIL host probe" >&2; cat "$OUT/host1.txt"; exit 1; }
"$OUT/bin/C122b-probe" > "$OUT/host2.txt"
"$OUT/bin/C122b-probe" > "$OUT/host3.txt"
cmp -s "$OUT/host1.txt" "$OUT/host2.txt" && cmp -s "$OUT/host2.txt" "$OUT/host3.txt" \
    || { echo "C122b-build: FAIL host output not deterministic" >&2; exit 1; }
cp -f "$OUT/host1.txt" "$GOLDEN"
_deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C122b-build: FAIL buildlock busy >1800s" >&2; exit 1; }
    sleep 5
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'C122 %s C122b-build\n' "$$" > "$COORD/buildlock/owner"
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
cp -f "$OUT/bin/C122b-probe" "$SYSROOT/usr/local/bin/C122b-probe"
chmod +x "$SYSROOT/usr/local/bin/C122b-probe"
cp -f "$GOLDEN" "$SYSROOT/usr/local/share/C122b-probe.host.txt"
shasum -a 256 "$SYSROOT/usr/local/bin/C122b-probe" "$SYSROOT/usr/local/share/C122b-probe.host.txt"
echo "C122b-build: PASS"
