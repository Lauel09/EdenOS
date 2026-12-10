#!/bin/sh
# X3: rebuild the libepoll shim into the private build's SRCKEY objdir
# (the objdir w1-build-ws.sh links libepoll.a from).  The objdir is keyed by
# the original source path in a cloned build.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
MISC=$BUILD$SRCKEY/Libraries/MiscLibs

"$TOOLS/clang" --sysroot=$SDK -I$ROOT/Libraries/MiscLibs \
  -mmacos-version-min=10.15 -Wno-nullability-completeness \
  -c "$ROOT/Libraries/MiscLibs/libepoll-shim.c" -o "$MISC/libepoll-shim.o"
"$TOOLS/ar" rcs "$MISC/libepoll.a" \
  "$MISC/libepoll-shim.o" "$MISC/libtimerfd.o"
echo "X3: rebuilt $MISC/libepoll.a"
