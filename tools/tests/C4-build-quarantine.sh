#!/bin/sh
# C4: rebuild libquarantine.dylib in the private SDK/sysroot (seeded-objdir
# pattern; see C4-build-featureflags.sh).  The umbrella already reexports
# /usr/lib/system/libquarantine.dylib, so no relink is needed here.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin

"$TOOLS/clang" -O2 -fPIC --sysroot="$SDK" -mmacos-version-min=10.15 \
    -shared -dynamiclib -umbrella System -fuse-ld="$TOOLS/ld64" \
    -Wl,-current_version,196.0.1 -Wl,-compatibility_version,1 \
    -Wl,-install_name,/usr/lib/system/libquarantine.dylib \
    -o "$SDK/usr/lib/system/libquarantine.dylib" \
    "$ROOT/Libraries/Libsystem/libquarantine/quarantine.c"
mkdir -p "$BUILD/sysroot/usr/lib/system"
cp -f "$SDK/usr/lib/system/libquarantine.dylib" \
      "$BUILD/sysroot/usr/lib/system/libquarantine.dylib"
cp -f "$ROOT/Libraries/Libsystem/libquarantine/quarantine.h" \
      "$SDK/usr/include/quarantine.h"
# Spec Docs/specs/libquarantine.md 1: all 49 SDK tbd names are exported.
TBD=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/lib/system/libquarantine.tbd
EXP=$(nm -gU "$SDK/usr/lib/system/libquarantine.dylib" | awk '{print $NF}')
n=0
for s in $(grep -oE "'?_+qtn_[a-z_]+'?" "$TBD" | tr -d "'" | sort -u); do
    n=$((n + 1))
    echo "$EXP" | grep -qx "$s" || {
        echo "C4-build-quarantine: $s missing" >&2; exit 1; }
done
[ "$n" -eq 49 ] || { echo "C4-build-quarantine: tbd lists $n names, expected 49" >&2; exit 1; }
echo "C4-build-quarantine: OK"
