#!/bin/bash
# E7: build the corecrypto kext component in the worktree's build clone and
# stage it into the sysroot so boots use the rebuilt crypto.  Never builds
# world/Libraries/Kernel; objdirs stay out of the source tree.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
B=${E7_BUILD:-$ROOT/../build}
SDK=$B/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
T=$B/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SYS=$B/sysroot

# Remove any products left by an earlier component build in the source tree.
find "$ROOT/Kernel/Extensions/corecrypto" -type f \( -name '*.o' -o -name '.depend.*' \) -delete
rm -rf "$ROOT/Kernel/Extensions/corecrypto/corecrypto.kext"

MAKESYSPATH="$ROOT/BSD/share/mk" \
bmake -C "$ROOT/Kernel/Extensions/corecrypto" \
    MAKEOBJDIRPREFIX="$B" \
    RAVYN_SDKROOT="$SDK" ROOT_SOURCE_DIR="$ROOT" \
    CC="$T/clang" CXX="$T/clang++" LD="$T/ld64" \
    MACOS_VERSION_MIN=10.15 all

OBJ=$B$ROOT/Kernel/Extensions/corecrypto/corecrypto.kext
[ -f "$OBJ/Contents/MacOS/corecrypto" ] || { echo "E7 build: no kext binary"; exit 1; }
mkdir -p "$SYS/System/Library/Extensions/corecrypto.kext/Contents/MacOS"
cp -f "$OBJ/Contents/MacOS/corecrypto" "$SYS/System/Library/Extensions/corecrypto.kext/Contents/MacOS/corecrypto"
cp -f "$ROOT/Kernel/Extensions/corecrypto/kext/Info.plist" \
      "$SYS/System/Library/Extensions/corecrypto.kext/Contents/Info.plist"
echo "E7 build: staged corecrypto.kext into $SYS/System/Library/Extensions"
