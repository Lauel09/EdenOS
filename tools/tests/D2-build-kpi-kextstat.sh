#!/bin/sh
# D2: cross-build the kextstat-equivalent probe and stage it in /usr/local/bin.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${D2_BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
mkdir -p "$TMP/D2" "$SYSROOT/usr/local/bin"

"$TOOLS/clang" -g -D__ravynos__ -mmacos-version-min=10.15 --sysroot=$SDK \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$TMP/D2/D2-kpi-kextstat" "$ROOT/tools/tests/D2-kpi-kextstat.c" \
  -framework IOKit -framework CoreFoundation -lSystem
cp -f "$TMP/D2/D2-kpi-kextstat" "$SYSROOT/usr/local/bin/D2-kpi-kextstat"
chmod 755 "$SYSROOT/usr/local/bin/D2-kpi-kextstat"
echo "D2: kextstat probe staged at /usr/local/bin/D2-kpi-kextstat"
