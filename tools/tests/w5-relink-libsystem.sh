#!/bin/bash
# W5 helper: relink libSystem.B.dylib with corecrypto_stubs.o included,
# adding -lSystem so the seeded umbrella resolves atfork/keymgr references
# that the member dylibs do not export (Apple's libSystem provides them).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
OBJ=$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Libraries/Libsystem
CC=$TOOLS/clang
LD=$TOOLS/ld64
INSTALL_NAME=/usr/lib/libSystem.B.dylib

# corecrypto_stubs.o is compiled by w5-build-libsystem.sh.
[ -f "$OBJ/corecrypto_stubs.o" ] || { echo "missing corecrypto_stubs.o" >&2; exit 2; }

# Re-stage the seeded libSystem TBD (deleted after the first successful link)
# so -lSystem resolves during this relink.
for t in libSystem.tbd libSystem.B.tbd; do
    [ -f "$SDK/usr/lib/$t" ] || cp -f "$BUILD/tbd-backup/$t" "$SDK/usr/lib/$t"
done

OBJS="$OBJ/init.o $OBJ/CompatibilityHacks.o $OBJ/stubs.o $OBJ/corecrypto_stubs.o"
REEXPORT="system_c system_blocks system_asl CrashReporterClient system_malloc \
system_platform system_darwin system_pthread system_kernel compiler_rt unwind \
xpc dyld launch dispatch system_m system_coreservices system_notify \
system_info copyfile macho removefile system_trace system_dnssd \
system_sandbox quarantine"
LINKS="compiler_rt dyld system_c c++ CrashReporterClient system_platform \
system_kernel system_blocks system_malloc system_info system_notify \
system_trace system_asl system_pthread dispatch xpc launch system_m"
REEXPORT_FLAGS=""; for l in $REEXPORT; do REEXPORT_FLAGS="$REEXPORT_FLAGS -Wl,-reexport-l$l"; done
LINK_FLAGS=""; for l in $LINKS; do LINK_FLAGS="$LINK_FLAGS -l$l"; done

"$CC" -fuse-ld="$LD" -shared -dylib \
  -o "$OBJ/libSystem.B.dylib" $OBJS \
  -mmacos-version-min=10.15 --sysroot="$SDK" \
  -Wl,-syslibroot,"$SDK/usr/lib" \
  -L"$SDK/usr/lib/system" -L"$SDK/usr/local/lib/system" -L"$SDK/usr/lib" \
  -Wl,-no_warn_inits -Wl,-install_name,"$INSTALL_NAME" \
  -Wl,-current_version,1254 -Wl,-compatibility_version,1.0.0 \
  -nodefaultlibs -dylib -Wl,-search_paths_first \
  $REEXPORT_FLAGS $LINK_FLAGS -lSystem \
  --ld-path="$LD"

# Install symlinks/framework and copy into SDK + sysroot.
"$ROOT/Libraries/Libsystem/xcodescripts/create_dylib_symlinks.sh" "$SDK" install normal
"$ROOT/Libraries/Libsystem/xcodescripts/create_dylib_symlinks.sh" "$SYSROOT" install normal
"$ROOT/Libraries/Libsystem/xcodescripts/create_system_framework.sh" "$SYSROOT" - - - normal
cp -f "$OBJ/libSystem.B.dylib" "$SDK/usr/lib/"
cp -f "$OBJ/libSystem.B.dylib" "$SYSROOT/usr/lib/"

echo "libSystem relinked with corecrypto stubs"
nm -m "$SYSROOT/usr/lib/libSystem.B.dylib" | grep -E 'cc_clear|ccdigest_init' | head
