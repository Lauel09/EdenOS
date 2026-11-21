#!/bin/bash
# X4 private-build helper: relink libSystem.B.dylib with the
# LC_REEXPORT_DYLIB of libcommonCrypto (Apple: libSystem.B.tbd reexports it).
#
# The cloned sysroot predates sprint 2, so we reuse W5's already-rebuilt
# Libsystem objects (corecrypto symbols + atfork fixes) from the shared build
# tree; the main-tree Makefile change makes `bmake world` do this natively.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
OBJ=$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Libraries/Libsystem
W5OBJ=/Users/ariya/Documents/ravyn-os-test/wt/W5/build/Users/ariya/Documents/ravyn-os-test/wt/W5/ravynos/Libraries/Libsystem

for f in init.o CompatibilityHacks.o stubs.o corecrypto_stubs.o; do
    [ -f "$OBJ/$f" ] || cp -f "$W5OBJ/$f" "$OBJ/$f"
done

cd "$OBJ"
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
  -Wl,-reexport-lcommonCrypto \
  -Wl,-reexport-lsystem_m -Wl,-reexport-lsystem_coreservices \
  -Wl,-reexport-lsystem_notify -Wl,-reexport-lsystem_info \
  -Wl,-reexport-lcopyfile -Wl,-reexport-lmacho \
  -Wl,-reexport-lremovefile -Wl,-reexport-lsystem_trace \
  -Wl,-reexport-lsystem_dnssd -Wl,-reexport-lsystem_sandbox -Wl,-reexport-lquarantine \
  -lcompiler_rt -ldyld -lsystem_c -lc++ -lCrashReporterClient \
  -lsystem_platform -lsystem_kernel -lsystem_blocks -lsystem_malloc \
  -lsystem_info -lsystem_notify -lsystem_trace -lsystem_asl \
  -lsystem_pthread -ldispatch -lxpc -llaunch -lsystem_m \
  --ld-path="$TOOLS/ld64" 2>/dev/null

cp -f libSystem.B.dylib "$SDK/usr/lib/libSystem.B.dylib"
cp -f libSystem.B.dylib "$BUILD/sysroot/usr/lib/libSystem.B.dylib"
otool -l "$BUILD/sysroot/usr/lib/libSystem.B.dylib" | grep -A2 LC_REEXPORT_DYLIB \
    | grep -q '/usr/lib/system/libcommonCrypto.dylib' || {
    echo 'X4-relink: FAILED to re-export libcommonCrypto' >&2; exit 1; }
echo 'X4-relink: libSystem.B re-exports libcommonCrypto OK'
