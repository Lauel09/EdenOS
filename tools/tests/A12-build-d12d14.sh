#!/bin/sh
# A12: build the DarwinBoot D12/D14 arm64 products into
# ../build/sysroot-arm64 (never the x86_64 sysroot):
#   System/Library/Frameworks/{CoreServices,Foundation,Onyx2D,SkyLight,
#     CoreGraphics}.framework   (D12 needs Foundation; D14 draw needs CG)
#   usr/local/bin/mathtest     (D12: libm, tools/tests)
#   usr/local/bin/fdntest      (D12: Foundation tool, tools/tests)
#   usr/local/bin/d14fbtest    (D14: /dev/fb mmap probe, tools/tests)
#   usr/local/bin/d14drawtest  (D14: CoreGraphics into /dev/fb, if CG built)
#
# Recipes mirror: top Makefile:232-291 (arm64 SDK/sysroot and
# --target=aarch64-apple-darwin substituted), Frameworks/Makefile SUBDIR
# order, and the macbuild.sh --target-arch arm64 variable set
# (tools/tests/A11-build-d9d11.sh env pattern). Takes coord/buildlock
# (bounded 600s), -j2. Usage: tools/tests/A12-build-d12d14.sh
# Exit: 0 = D12 products staged arm64 (D14 draw may be SKIPped, reported);
#       2 = prerequisites missing; 1 = a mandatory product failed.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
cd "$ROOT" || exit 1

[ -d "$SDK" ] || { echo "A12-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -f "$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" ] \
    || { echo "A12-build: SKIP arm64 CoreFoundation not staged (lane A3 product missing)" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "A12-build: SKIP toolchain clang missing" >&2; exit 2; }

# --- build lock (bounded) ---------------------------------------------------
_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "A12-build: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'A12 %s A12-build-d12d14\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

# --- arm64 compiler wrappers (A11-build-d9d11.sh:45-63) ---------------------
_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
command -v bison >/dev/null && export YACC="$(command -v bison) -y"
command -v flex >/dev/null && export LEX="$(command -v flex)"

# Top-Makefile plumbing vars (A11 pattern), arm64 overrides after capture.
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
# NOTE: values are accumulated as positional parameters, not a word string:
# PROD_FAMILY="Pre Alpha" would otherwise split into a bogus bmake target
# "Alpha" (the A11 script's MKARGS string has this latent bug; see A12.md).
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK \
    MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang \
    HOST_CXX=/usr/bin/clang++

fwbin() { # $1=framework $2=version-letter
    echo "$SYSROOT/System/Library/Frameworks/$1.framework/Versions/$2/$1"
}

# --- arm64 SDK sys/cdefs.h sync (lane A12) ----------------------------------
# The staged ravynOS-arm64.sdk carries an older sys/cdefs.h whose MacOSX
# block defines __DARWIN_ONLY_64_BIT_INO_T/__DARWIN_ONLY_VERS_1050 = 0
# unconditionally, so arm64 objects reference _stat$INODE64/_select$1050,
# which arm64 libSystem does not export (host probe:
# out/A12/probe/p.c -> base.o has $INODE64/$1050 even with -D flags, since
# the header redefines them to 0). The in-tree source header
# Developer/ravynOS.sdk/usr/include/sys/cdefs.h (identical to the x86_64
# SDK copy) has the host-SDK arch guard: non-x86 -> 1/1, plain symbols.
# Sync that one header into the arm64 SDK; on a header change drop the
# Foundation objects (bmake does not rebuild on header changes).
SRCCDEFS="$ROOT/Developer/ravynOS.sdk/usr/include/sys/cdefs.h"
SDKCDEFS="$SDK/usr/include/sys/cdefs.h"
FDNOBJ="$BUILD/out/arm64-obj$ROOT/Frameworks/Foundation"
if ! cmp -s "$SRCCDEFS" "$SDKCDEFS"; then
    echo "A12-build: syncing sys/cdefs.h into arm64 SDK (INODE64/1050 fix)"
    chmod u+w "$SDKCDEFS" 2>/dev/null || true
    cp -f "$SRCCDEFS" "$SDKCDEFS"
    [ -d "$FDNOBJ" ] && find "$FDNOBJ" -name '*.o' -delete
    rm -f "$FDNOBJ/libFoundation.a"
fi

echo "A12-build: CoreServices (arm64) -> sysroot-arm64 + SDK"
bmake -C "$ROOT/Frameworks/CoreServices" "$@" -j2 all
echo "A12-build: Foundation (arm64) -> sysroot-arm64 + SDK"
# The bmake link step fails on arm64: ld64 prefers the arm64 SDK's Apple
# .tbd stubs (public API only) over the real binaries beside them, so the
# SPI symbols Foundation needs (_CFSetupFoundationBridging,
# __CFNonObjCGetRetainCount, _lookUpImpOrForward) are undefined. The
# archive still builds; tolerate the link failure and relink w5-style
# against the real sysroot-arm64 binaries below (x86_64 SDK carries real
# binaries only, so this is arm64-specific; see Docs/arm64/A12.md).
bmake -C "$ROOT/Frameworks/Foundation" "$@" -j2 all \
    || echo "A12-build: WARN bmake Foundation link failed; relinking against real binaries"
[ -f "$FDNOBJ/libFoundation.a" ] || { echo "A12-build: FAIL libFoundation.a missing after bmake" >&2; exit 1; }
FWBIN="$FDNOBJ/Foundation.framework/Versions/C/Foundation"
mkdir -p "$(dirname "$FWBIN")"
echo "A12-build: relinking Foundation against real arm64 binaries (w5-style)"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -shared -dylib \
    -o "$FWBIN" \
    -Wl,-force_load,"$FDNOBJ/libFoundation.a" \
    --sysroot="$SDK" \
    -Wl,-current_version,1677.104.0 -Wl,-compatibility_version,300.0.0 \
    -mmacos-version-min=10.15 --ld-path="$TC/usr/bin/ld64" \
    -Wl,-install_name,/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation \
    -Wl,-reexport_library,"$SYSROOT/usr/lib/libobjc.A.dylib" \
    -Wl,-reexport_library,"$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
    "$SYSROOT/usr/lib/libSystem.B.dylib" "$SYSROOT/usr/lib/libicucore.A.dylib" \
    || { echo "A12-build: FAIL Foundation relink against real binaries" >&2; exit 1; }
for dest in "$SDK/System/Library/Frameworks" "$SYSROOT/System/Library/Frameworks"; do
    rm -rf "$dest/Foundation.framework"
    cp -Rf "$FDNOBJ/Foundation.framework" "$dest/Foundation.framework"
done
[ -f "$(fwbin Foundation C)" ] || { echo "A12-build: FAIL Foundation binary not staged" >&2; exit 1; }

CG_OK=1
for fw in Onyx2D SkyLight CoreGraphics; do
    echo "A12-build: $fw (arm64, best-effort for D14 draw)"
    bmake -C "$ROOT/Frameworks/$fw" "$@" -j2 all || { echo "A12-build: WARN $fw arm64 build failed (D14 draw blocked, D12 unaffected)" >&2; CG_OK=0; }
done

echo "A12-build: probes (direct clang, arm64; top Makefile:232-291 recipes)"
TMP=$(mktemp -d "${TMPDIR:-/tmp}/A12build.XXXXXX")
trap 'rm -rf "$COORD/buildlock" "$TMP"' EXIT INT TERM
mkdir -p "$SYSROOT/usr/local/bin"
CLANG="$TC/usr/bin/clang"
"$CLANG" --target=aarch64-apple-darwin -fno-builtin \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$TMP/mathtest" "$ROOT/tools/tests/mathtest.c"
# Top-Makefile fdntest recipe verbatim: no -F sysroot (the sysroot
# CoreServices headers import <CFNetwork/CFNetwork.h>, which is staged
# only nested under the SDK's CoreServices; clang resolves it there).
# The SDK Foundation binary is ours (installed by the relink above), so
# -framework Foundation resolves to the real arm64 binary.
"$CLANG" --target=aarch64-apple-darwin -fobjc-exceptions \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$TMP/fdntest" "$ROOT/tools/tests/fdntest.m" -framework Foundation
"$CLANG" --target=aarch64-apple-darwin \
    -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$TMP/d14fbtest" "$ROOT/tools/tests/d14fbtest.c"
for f in mathtest fdntest d14fbtest; do
    cp -f "$TMP/$f" "$SYSROOT/usr/local/bin/$f"
    chmod 755 "$SYSROOT/usr/local/bin/$f"
done

if [ "$CG_OK" = 1 ] && [ -f "$(fwbin CoreGraphics A)" ]; then
    "$CLANG" --target=aarch64-apple-darwin -c -fobjc-exceptions -fobjc-arc \
        -mmacos-version-min=10.15 --sysroot="$SDK" \
        -o "$TMP/d14drawtest.o" "$ROOT/tools/tests/d14drawtest.m"
    "$CLANG" --target=aarch64-apple-darwin \
        -mmacos-version-min=10.15 --sysroot="$SDK" \
        --ld-path="$TC/usr/bin/ld64" -F"$SYSROOT/System/Library/Frameworks" \
        -o "$TMP/d14drawtest" "$TMP/d14drawtest.o" \
        -framework Foundation -framework CoreGraphics -framework Onyx2D \
        -framework CoreFoundation
    cp -f "$TMP/d14drawtest" "$SYSROOT/usr/local/bin/d14drawtest"
    chmod 755 "$SYSROOT/usr/local/bin/d14drawtest"
    echo "A12-build: d14drawtest staged"
else
    echo "A12-build: SKIP d14drawtest (CoreGraphics arm64 not built; see WARN above)"
fi

echo "A12-build: staged products (expect Mach-O arm64):"
for p in usr/local/bin/mathtest usr/local/bin/fdntest usr/local/bin/d14fbtest \
         System/Library/Frameworks/Foundation.framework/Versions/C/Foundation \
         System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation; do
    if [ -e "$SYSROOT/$p" ]; then
        printf '  %-62s %s\n' "$p" "$(file -b "$SYSROOT/$p" 2>/dev/null | cut -c1-60)"
    else
        echo "A12-build: FAIL missing staged $SYSROOT/$p" >&2; exit 1
    fi
done
if [ -e "$SYSROOT/usr/local/bin/d14drawtest" ]; then
    printf '  %-62s %s\n' "usr/local/bin/d14drawtest" "$(file -b "$SYSROOT/usr/local/bin/d14drawtest" | cut -c1-60)"
fi
SL="$TC/usr/bin/otool"
for p in usr/local/bin/fdntest usr/local/bin/d14drawtest; do
    [ -e "$SYSROOT/$p" ] || continue
    echo "A12-build: $p depends on:"
    "$SL" -L "$SYSROOT/$p" 2>/dev/null | sed -n '2,8p' | sed 's/^/    /'
done
for p in usr/local/bin/mathtest usr/local/bin/fdntest usr/local/bin/d14fbtest; do
    case "$(file -b "$SYSROOT/$p")" in
        *arm64*) ;;
        *) echo "A12-build: FAIL $p is not arm64: $(file -b "$SYSROOT/$p")" >&2; exit 1 ;;
    esac
done
echo "A12-build: PASS (d14drawtest staged: $([ -e "$SYSROOT/usr/local/bin/d14drawtest" ] && echo yes || echo no))"
