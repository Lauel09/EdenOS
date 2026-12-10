#!/bin/sh
# C4: surgically build libsystem_featureflags.dylib and relink the libSystem
# umbrella in the private sysroot.  A full `bmake` of Libsystem in a worktree
# rebuilds unrelated MIG objects against an incomplete private SDK (see
# c4-build3.log), so follow B5-build-libsystem-c.sh's seeded-objdir pattern.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SEED=$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Libraries/Libsystem
[ -f "$SEED/init.o" ] || { echo "C4-build: no seeded objdir" >&2; exit 2; }

# 1. Apple's libsystem_featureflags dylib: SDK install name and version from
#    the host SDK's libSystem.tbd (current-version 101).
"$TOOLS/clang" -O2 -fPIC --sysroot="$SDK" -mmacos-version-min=10.15 \
    -shared -dynamiclib -umbrella System -fuse-ld="$TOOLS/ld64" \
    -Wl,-current_version,101 -Wl,-compatibility_version,1 \
    -Wl,-install_name,/usr/lib/system/libsystem_featureflags.dylib \
    -o "$SDK/usr/lib/system/libsystem_featureflags.dylib" \
    "$ROOT/Libraries/Libsystem/libsystem_featureflags/featureflags.c"
mkdir -p "$BUILD/sysroot/usr/lib/system"
cp -f "$SDK/usr/lib/system/libsystem_featureflags.dylib" \
      "$BUILD/sysroot/usr/lib/system/libsystem_featureflags.dylib"
nm -gU "$SDK/usr/lib/system/libsystem_featureflags.dylib" \
    | awk '{print $NF}' | grep -qx __os_feature_enabled_impl
nm -gU "$SDK/usr/lib/system/libsystem_featureflags.dylib" \
    | awk '{print $NF}' | grep -qx __os_feature_enabled_simple_impl

# 2. Relink the umbrella exactly as Libraries/Libsystem/Makefile does, adding
#    -Wl,-reexport-lsystem_featureflags (already committed in the Makefile).
cd "$SEED"
"$TOOLS/clang" -fuse-ld="$TOOLS/ld64" -shared -dylib -o libSystem.B.dylib \
    init.o CompatibilityHacks.o stubs.o corecrypto_stubs.o \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -Wl,-syslibroot,"$SDK/usr/lib" \
    -L"$SDK/usr/lib/system" -L"$SDK/usr/local/lib/system" -L"$SDK/usr/lib" \
    -Wl,-no_warn_inits -Wl,-install_name,/usr/lib/libSystem.B.dylib \
    -Wl,-current_version,1254 -Wl,-compatibility_version,1.0.0 \
    -nodefaultlibs -dylib -Wl,-search_paths_first \
    -Wl,-reexport-lsystem_c -Wl,-reexport-lsystem_blocks \
    -Wl,-reexport-lsystem_asl -Wl,-reexport-lCrashReporterClient \
    -Wl,-reexport-lsystem_malloc -Wl,-reexport-lsystem_platform \
    -Wl,-reexport-lsystem_darwin -Wl,-reexport-lsystem_pthread \
    -Wl,-reexport-lsystem_kernel -Wl,-reexport-lcompiler_rt \
    -Wl,-reexport-lunwind -Wl,-reexport-lxpc -Wl,-reexport-ldyld \
    -Wl,-reexport-llaunch -Wl,-reexport-ldispatch \
    -Wl,-reexport-lcommonCrypto -Wl,-reexport-lsystem_m \
    -Wl,-reexport-lsystem_coreservices -Wl,-reexport-lsystem_notify \
    -Wl,-reexport-lsystem_info -Wl,-reexport-lcopyfile -Wl,-reexport-lmacho \
    -Wl,-reexport-lremovefile -Wl,-reexport-lsystem_trace \
    -Wl,-reexport-lsystem_dnssd -Wl,-reexport-lsystem_sandbox \
    -Wl,-reexport-lquarantine -Wl,-reexport-lsystem_featureflags \
    -lcompiler_rt -ldyld -lsystem_c -lc++ -lCrashReporterClient \
    -lsystem_platform -lsystem_kernel -lsystem_blocks -lsystem_malloc \
    -lsystem_info -lsystem_notify -lsystem_trace -lsystem_asl \
    -lsystem_blocks -lsystem_pthread -ldispatch -lxpc -llaunch -lsystem_m
cp -f libSystem.B.dylib "$SDK/usr/lib/libSystem.B.dylib"
cp -f libSystem.B.dylib "$BUILD/sysroot/usr/lib/libSystem.B.dylib"
# Reexports are LC_REEXPORT_DYLIBs, not local nm entries: check the load
# command (symaudit's reexport closure finds the symbols there).
otool -l "$BUILD/sysroot/usr/lib/libSystem.B.dylib" \
    | grep -A2 LC_REEXPORT_DYLIB | grep -q '/usr/lib/system/libsystem_featureflags.dylib' || {
        echo "C4-build: umbrella lacks featureflags reexport" >&2; exit 1; }
echo "C4-build-featureflags: OK"
