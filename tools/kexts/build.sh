#!/bin/sh
# E4: build the Apple OSS kexts named in kexts.conf from their *unmodified*
# fetched sources, using Apple's pbxproj settings and ravynOS's built SDK.
# No fetched source file is edited: build-time variable substitution happens
# only on copies staged into the .kext bundle, as Xcode's Info.plist step does.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
BUILD=$ROOT/../build
SRC=$RT/wt/E4/kexts-src
OUT=$RT/wt/E4/kexts-build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
XNUOBJ=$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Kernel/xnu
# The worktree's build clone is an APFS clone of the main build, so objdirs are
# keyed by the main tree path (xnu-boot.sh uses the same fallback).
if [ ! -d "$XNUOBJ/EXPORT_HDRS" ]; then
    XNUOBJ=$(find "$BUILD" -type d -path '*/Kernel/xnu' -maxdepth 9 2>/dev/null | head -1)
fi
CONF=$ROOT/tools/kexts/kexts.conf
export PATH="$TC:$PATH"

CXX="$TC/clang++"
# -Wno-error=c++11-narrowing matches the older Apple clang these sources were
# built with (C++98-era char arrays with values >127); no source is edited.
COMMON="-target x86_64-apple-darwin19 -mmacos-version-min=10.15 -fapple-kext \
  -fno-exceptions -fno-rtti -O2 -w -Wno-error=c++11-narrowing -DKERNEL -DKERNEL_PRIVATE"
INCLUDES="--sysroot=$SDK -I$SDK/usr/include -I$SDK/usr/local/include \
  -I$SDK/usr/local/include/kernel -I$XNUOBJ/EXPORT_HDRS -I$XNUOBJ/EXPORT_HDRS/osfmk \
  -I$SDK/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders \
  -I$ROOT/Kernel/xnu -I$ROOT/Kernel/xnu/iokit -I$ROOT/Kernel/xnu/osfmk \
  -I$ROOT/Kernel/xnu/bsd -I$ROOT/Kernel/xnu/libkern \
  -I$ROOT/Kernel/xnu/EXTERNAL_HEADERS"
# No -lkmod: kmod_glue.c supplies its symbols with the correct __cxa_atexit ABI
# (libkmod.a's c_start.o defines it as a void no-op that panics clang kexts).
LDFLAGS="-nostdlib -Wl,-bundle -Wl,-undefined,dynamic_lookup -Wl,-kext \
  -Wl,-segalign,0x1000"

mkdir -p "$OUT"

build_one() {
    name=$1 repo=$2 tag=$3 bid=$4 bver=$5 cls=$6 subdir=$7 plist=$8 srcs=$9
    dir=$SRC/$repo
    [ -d "$dir" ] || { echo "E4-BUILD FAIL $name: no source (run fetch.sh)"; return 1; }
    srcdir=$dir
    [ "$subdir" = . ] || srcdir=$dir/$subdir
    work=$OUT/$name
    rm -rf "$work"
    mkdir -p "$work/obj" "$work/shim"

    # Apple's InstallHeaders target installs the kext's public headers into
    # IOKit.framework.  Our SDK does not carry them yet, so expose the exact
    # headers from the same fetched Apple source through a build-time include
    # shim (a symlink farm; no source is changed).
    if [ "$name" = IONetworkingFamily ]; then
        mkdir -p "$work/shim/IOKit/network"
        for h in "$srcdir"/*.h; do
            ln -sf "$h" "$work/shim/IOKit/network/$(basename "$h")"
        done
    fi
    # IOHIDFamily's own IOKit/hidsystem headers live under IOHIDSystem/; the
    # SDK does not install them.  Expose them as Apple's InstallHeaders does.
    extra_inc=""
    if { [ "$name" = IOHIDTestDriver ] || [ "$name" = IOHIDFamily ]; } &&
       [ -d "$dir/IOHIDSystem/IOKit" ]; then
        # Mirror Apple's InstallHeaders/CopyFiles targets: IOKit/hidsystem/*
        # from IOHIDSystem/IOKit and IOKit/hidevent/{IOHIDEventService,
        # IOHIDEventDriver}.h from the IOHIDFamily sources.  Symlinks only.
        mkdir -p "$work/shim/IOKit"
        for h in "$dir"/IOHIDSystem/IOKit/*; do
            [ "$(basename "$h")" = hidsystem ] && continue
            [ -e "$h" ] && ln -sfn "$h" "$work/shim/IOKit/$(basename "$h")"
        done
        # Use a real hidsystem directory: quoted includes in IOHIDSystem.h
        # resolve next to the copy, so expose both its installed headers and
        # its private IOHIDSystem/*.h neighbours as symlinks (never edit source).
        mkdir -p "$work/shim/IOKit/hidsystem"
        for h in "$dir"/IOHIDSystem/IOKit/hidsystem/*.h "$dir"/IOHIDSystem/*.h; do
            [ -f "$h" ] &&
                ln -sf "$h" "$work/shim/IOKit/hidsystem/$(basename "$h")"
        done
        mkdir -p "$work/shim/IOKit/hidevent"
        for h in IOHIDEventService.h IOHIDEventDriver.h; do
            [ -f "$srcdir/$h" ] &&
                ln -sf "$srcdir/$h" "$work/shim/IOKit/hidevent/$h"
        done
        # The SDK's IOKit/hid/*.h are newer (HIDDriverKit-split); the sources
        # must see the matching headers from their own 10.15 tag.
        mkdir -p "$work/shim/IOKit/hid"
        for h in "$srcdir"/*.h; do
            b=$(basename "$h")
            # A few SDK headers are newer and carry constants the 10.15 OSS
            # copies lack (AppleHIDUsageTables.h in the OSS tree is an empty
            # license stub).  Use the SDK copy for those, the tag's own for the
            # rest (its IOHIDInterface.h predates the HIDDriverKit split).
            case "$b" in
              AppleHIDUsageTables.h|IOHIDPrivateKeys.h|IOHIDUsageTables.h)
                h="$SDK/System/Library/Frameworks/IOKit.framework/Headers/hid/$b" ;;
            esac
            ln -sf "$h" "$work/shim/IOKit/hid/$b"
        done
        extra_inc="-I$dir/IOHIDSystem/IOKit/hidsystem -I$dir/IOHIDSystem \
 -I$dir/IOHIDSystem/IOHIDDescriptorParser"
        # The SDK's kernel os/object.h uses a newer API_AVAILABLE scheme than
        # the 10.15 XNU headers provide: expose XNU's own copy first.
        mkdir -p "$work/shim/os"
        ln -sf "$ROOT/Kernel/xnu/libkern/os/object.h" "$work/shim/os/object.h"
        # The OSS tree's AppleHIDUsageTables.h is an empty license stub; Apple's
        # build gets the usage constants from the SDK copy.  Force-include it
        # on the command line (no source is edited).
        case "$name" in IOHIDFamily|IOHIDTestDriver)
            # clang++ puts libc++'s <math.h> ahead of the C one; these sources
            # want the C header (no C++ standard library in the kernel).
            extra_inc="$extra_inc -nostdinc++ \
 -include $SDK/System/Library/Frameworks/IOKit.framework/Headers/hid/AppleHIDUsageTables.h \
 -include $SDK/System/Library/Frameworks/IOKit.framework/Headers/hid/IOHIDPrivateKeys.h"
            ;;
        esac
    fi
    # The SDK lacks IOKit/scsi and IOKit/storage headers installed by the
    # IOSCSIArchitectureModelFamily InstallHeaders target.  Expose the exact
    # headers from the fetched Apple source through the build-time shim.
    case "$name" in IOSCSIParallelFamily|AppleSCSIHBAEmulator)
        mkdir -p "$work/shim/IOKit/scsi" "$work/shim/IOKit/storage"
        for h in "$SRC"/IOSCSIArchitectureModelFamily/IOSCSIArchitectureModel/*.h; do
            ln -sf "$h" "$work/shim/IOKit/scsi/$(basename "$h")"
        done
        for h in "$SRC"/IOSCSIArchitectureModelFamily/*.h; do
            ln -sf "$h" "$work/shim/IOKit/storage/$(basename "$h")"
        done
        extra_inc="$extra_inc -I$SRC/IOSCSIArchitectureModelFamily/IOSCSIArchitectureModel"
        ;;
    esac
    # IOPCIFamily ships IOKitUser/IOPCIDevice.h under Gravity/Headers for its
    # InstallHeaders target; expose that tree the same way.
    if [ "$name" = AppleSamplePCI ] && [ -d "$dir/Gravity/Headers" ]; then
        extra_inc="$extra_inc -I$dir/Gravity/Headers"
    fi
    # IONDRVSupport includes IOKit/pci/IOAGPDevice.h, installed by the
    # IOPCIFamily InstallHeaders target; expose it from the fetched source.
    if { [ "$name" = IONDRVSupport ] || [ "$name" = IOGraphicsFamily ]; } &&
       [ -d "$SRC/IOPCIFamily/IOKit" ]; then
        extra_inc="$extra_inc -I$SRC/IOPCIFamily"
        [ -d "$SRC/IOPCIFamily/Gravity/Headers" ] &&
            extra_inc="$extra_inc -I$SRC/IOPCIFamily/Gravity/Headers"
        [ -d "$dir/IOGraphicsFamily" ] &&
            extra_inc="$extra_inc -I$dir/IOGraphicsFamily"
        if [ -d "$dir/IONDRVSupport/IOKit" ]; then
            mkdir -p "$work/shim/IOKit/ndrvsupport"
            for h in "$dir"/IONDRVSupport/IOKit/ndrvsupport/*.h; do
                ln -sf "$h" "$work/shim/IOKit/ndrvsupport/$(basename "$h")"
            done
        fi
        [ -d "$dir/GTrace/Kernel" ] &&
            extra_inc="$extra_inc -I$dir/GTrace/Kernel"
        [ -d "$dir/GMetric" ] && extra_inc="$extra_inc -I$dir/GMetric"
        # <osmemory> is a header (no extension) in the IOGraphics InstallHeaders
        # tree; our SDK does not install it.
        [ -d "$dir/IOGraphicsFamily/IOKit/graphics/tl" ] &&
            extra_inc="$extra_inc -I$dir/IOGraphicsFamily/IOKit/graphics/tl"
    fi

    # Source list as declared by Apple's project.pbxproj Sources build phase.
    if [ "$srcs" = '*' ]; then
        set -- "$srcdir"/*.cpp "$srcdir"/*.c
    else
        set --
        for s in $srcs; do set -- "$@" "$srcdir/$s"; done
    fi

    objs=""
    for f in "$@"; do
        [ -f "$f" ] || continue
        base=$(basename "$f")
        o="$work/obj/${base%.*}.o"
        # Apple builds .c sources as C (not C++); use clang for them.
        case "$f" in *.c) CCX="$TC/clang" ;; *) CCX="$CXX" ;; esac
        # IOHIDTestDriver carries unmodified IOHIDDevice implementation objects
        # from the same tag: keep them private so kxld does not register them
        # twice against the in-tree IOHIDFamily kext.
        privflags=""
        if [ "$name" = IOHIDTestDriver ] && [ "$base" != IOHIDTestDriver.cpp ]; then
            privflags="-fvisibility=hidden"
        fi
        # shellcheck disable=SC2086
        $CCX $COMMON $privflags -I"$work/shim" $INCLUDES $extra_inc -I"$srcdir" -I"$dir" \
            -D__PRIVATE_SPI__ -DIOASSERT=1 -DPRIVATE \
            -c "$f" -o "$o" || { echo "E4-BUILD FAIL $name: compile $base"; return 1; }
        objs="$objs $o"
    done

    # Match rvn.kext.mk's kmod_info generation exactly.
    cat > "$work/obj/kmod_info.c" <<EOF
#include <mach/kmod.h>
extern kern_return_t _start(kmod_info_t *ki, void *data);
extern kern_return_t _stop(kmod_info_t *ki, void *data);
__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL("$bid", "$bver", _start, _stop)
__private_extern__ kmod_start_func_t *_realmain = 0;
__private_extern__ kmod_stop_func_t *_antimain = 0;
__private_extern__ int _kext_apple_cc = __APPLE_CC__;
EOF
    # shellcheck disable=SC2086
    $CXX $COMMON -x c -c "$work/obj/kmod_info.c" -o "$work/obj/kmod_info.o" \
        $INCLUDES -I"$work/shim" -I"$srcdir" -I"$dir" || { echo "E4-BUILD FAIL $name: kmod_info"; return 1; }

    # Apple's -lkmodc++/-lkmod supply these symbols inside every kext; our SDK
    # has no libkmodc++ and libkmod.a's __cxa_atexit is broken.  Link ravyn's
    # equivalent glue instead (see kmod_glue.c).
    $CXX $COMMON $INCLUDES -x c -c "$ROOT/tools/kexts/kmod_glue.c" \
        -o "$work/obj/kmod_glue.o" || { echo "E4-BUILD FAIL $name: kmod glue"; return 1; }

    bundle=$work/$name.kext
    mkdir -p "$bundle/Contents/MacOS"
    # shellcheck disable=SC2086
    $CXX -o "$bundle/Contents/MacOS/$name" $objs "$work/obj/kmod_info.o" \
        "$work/obj/kmod_glue.o" $LDFLAGS || { echo "E4-BUILD FAIL $name: link"; return 1; }

    # Xcode's Info.plist build step substitutes build variables on a copy.
    p="$srcdir/$plist"
    [ -f "$p" ] || { echo "E4-BUILD FAIL $name: no Info.plist at $p"; return 1; }
    sed -e "s|\$(PRODUCT_BUNDLE_IDENTIFIER)|$bid|g" \
        -e "s|\$(EXECUTABLE_NAME)|$name|g" \
        -e "s|\${PRODUCT_NAME}|$name|g" \
        -e "s|\$(PRODUCT_NAME)|$name|g" \
        -e "s|\$(IOHIDFAMILY_COPYRIGHT)|Copyright (c) Apple Inc.|g" \
        "$p" > "$bundle/Contents/Info.plist"

    echo "E4-BUILD OK $name $tag $(git -C "$dir" rev-parse --short HEAD) $bundle"
}

rc=0
while IFS='|' read -r name repo tag bid bver cls subdir plist srcs || [ -n "$name" ]; do
    case "$name" in ''|\#*) continue ;; esac
    build_one "$name" "$repo" "$tag" "$bid" "$bver" "$cls" "$subdir" "$plist" "$srcs" || rc=1
done < "$CONF"
exit $rc
