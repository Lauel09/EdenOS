#!/bin/sh
# E2: cross-build Apple's mount_msdos into the guest sysroot (/usr/local/bin).
# mount_msdos calls getvfsbyname("msdos") and kextloads msdosfs.kext itself
# (Kernel/Extensions/msdosfs/mount_msdos.tproj/mount_msdos.c:397-412).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot

"$TOOLS/clang" -w -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
    -F"$SDK/System/Library/Frameworks" \
    -I"$ROOT/Kernel/Extensions/msdosfs/include" \
    -I"$ROOT/BSD/lib/libutil" \
    -I"$ROOT/Kernel/Extensions/IOStorageFamily" \
    -o "$SYSROOT/usr/local/bin/mount_msdos" \
    "$ROOT/Kernel/Extensions/msdosfs/mount_msdos.tproj/mount_msdos.c" \
    "$ROOT/BSD/lib/libutil/getmntopts.c" \
    -framework IOKit -framework CoreFoundation -L"$SDK/usr/lib" -lSystem
chmod 755 "$SYSROOT/usr/local/bin/mount_msdos"
echo "E2-build-mountmsdos: staged /usr/local/bin/mount_msdos"
