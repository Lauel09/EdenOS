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
    -Wl,-current_version,110.0.3 -Wl,-compatibility_version,1 \
    -Wl,-install_name,/usr/lib/system/libquarantine.dylib \
    -o "$SDK/usr/lib/system/libquarantine.dylib" \
    "$ROOT/Libraries/Libsystem/libquarantine/quarantine.c"
mkdir -p "$BUILD/sysroot/usr/lib/system"
cp -f "$SDK/usr/lib/system/libquarantine.dylib" \
      "$BUILD/sysroot/usr/lib/system/libquarantine.dylib"
cp -f "$ROOT/Libraries/Libsystem/libquarantine/quarantine.h" \
      "$SDK/usr/include/quarantine.h"
for s in __qtn_file_alloc __qtn_file_init_with_path __qtn_file_get_flags \
         __qtn_file_set_flags __qtn_file_get_identifier __qtn_file_apply_to_path; do
    nm -gU "$SDK/usr/lib/system/libquarantine.dylib" \
        | awk '{print $NF}' | grep -qx "$s" || {
            echo "C4-build-quarantine: $s missing" >&2; exit 1; }
done
echo "C4-build-quarantine: OK"
