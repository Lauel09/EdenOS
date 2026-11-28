#!/bin/sh
# E4: cross-build the IORegistry/kext probe and stage it in /usr/local/bin.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${E4_BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
mkdir -p "$TMP/E4/inc" "$SYSROOT/usr/local/bin"
# The sysroot's IOKit.framework carries binaries only; its headers live in the
# SDK.  Expose them under IOKit/ for the framework-style includes.
ln -sfn "$SDK/System/Library/Frameworks/IOKit.framework/Versions/A/Headers" \
  "$TMP/E4/inc/IOKit"

"$TOOLS/clang" -g -D__ravynos__ -mmacos-version-min=10.15 --sysroot=$SDK \
  -I"$TMP/E4/inc" -I$SDK/usr/local/include \
  -o "$TMP/E4/E4-ioreg" "$ROOT/tools/tests/E4-ioreg.c" \
  -framework IOKit -framework CoreFoundation -lSystem
"$TOOLS/clang" -g -D__ravynos__ -mmacos-version-min=10.15 --sysroot=$SDK \
  -I"$TMP/E4/inc" -I$SDK/usr/local/include \
  -o "$TMP/E4/E4-names" "$ROOT/tools/tests/E4-names.c" \
  -framework IOKit -framework CoreFoundation -lSystem 2>/dev/null
cp -f "$TMP/E4/E4-ioreg" "$SYSROOT/usr/local/bin/E4-ioreg"
cp -f "$TMP/E4/E4-names" "$SYSROOT/usr/local/bin/E4-names" 2>/dev/null || true
chmod 755 "$SYSROOT/usr/local/bin/E4-ioreg" "$SYSROOT/usr/local/bin/E4-names" 2>/dev/null || true
echo "E4: IORegistry probes staged at /usr/local/bin/E4-ioreg, E4-names"
