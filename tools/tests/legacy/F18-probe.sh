#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build the F18 host-SDK umbrella probes (one per umbrella, each linked
# against its umbrella so launch proves the load chain), write the host
# golden output and stage them in the F18 sysroot under the build lock.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../build" ]; then BASE=$(CDPATH= cd -- "$ROOT/.." && pwd -P); else BASE=$(CDPATH= cd -- "$ROOT/../.." && pwd -P); fi
SYSROOT=${F18_SYSROOT:-$BASE/build/sysroot-F18}
OUT=$ROOT/out/F18
GOLD=$OUT/F18-probe.host.txt
BINDIR=$OUT/bin
HOSTCC=$(xcrun --find clang)
HOSTSDK=$(xcrun --show-sdk-path)
mkdir -p "$BINDIR"
: > "$GOLD"

_build() {
    name=$1 fw=$2
    "$HOSTCC" -arch arm64 -isysroot "$HOSTSDK" -O1 -mmacosx-version-min=11.0 -Wno-deprecated-declarations \
        -o "$BINDIR/F18-$name-probe" "$ROOT/tools/tests/F18-probe.m" \
        -framework "$fw" || { echo "F18-probe: FAIL link $name" >&2; exit 1; }
    echo "## $name: otool -L" >> "$GOLD"
    otool -L "$BINDIR/F18-$name-probe" | sed -n '2,20p' >> "$GOLD"
    echo "## $name: run" >> "$GOLD"
    "$BINDIR/F18-$name-probe" "$name" >> "$GOLD" 2>&1 || echo "rc=$?" >> "$GOLD"
}

_build cocoa Cocoa
_build appkit AppKit
_build applicationservices ApplicationServices
_build coreservices CoreServices
_build quartzcore QuartzCore

L=$BASE/coord/buildlock
n=0
until mkdir "$L" 2>/dev/null; do
    n=$((n + 1))
    [ $n -lt 450 ] || { echo "F18-probe: FAIL buildlock busy" >&2; exit 1; }
    sleep 2
done
trap 'rm -rf "$L"' EXIT INT TERM
printf 'F18 %s F18-probe\n' "$$" > "$L/owner"
mkdir -p "$SYSROOT/usr/local/bin"
for p in "$BINDIR"/F18-*-probe; do
    cp "$p" "$SYSROOT/usr/local/bin/"
done
rm -rf "$L"
trap - EXIT INT TERM
echo "F18-probe: PASS golden $GOLD"
