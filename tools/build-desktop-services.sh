#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Builds the background services the desktop needs that have no CMake target,
# then stages them with their launch files, the fonts and the system symbols.
# tools/build-image.sh runs this after the CMake targets.
#
# Usage: tools/build-desktop-services.sh arm64|amd64
#   EDEN_BUILD_DIR   build folder (default ../build)
#   EDEN_SDKROOT     SDK for the architecture (required)
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD=${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/../build" && pwd -P)}
ARCH=${1:-}
case "$ARCH" in
    arm64) TRIPLE=aarch64-apple-darwin19 PRESET=arm64 BSDARCH=arm64 MIN=11.0 SAFE= ;;
    amd64) TRIPLE=x86_64-apple-darwin19 PRESET=x86_64 BSDARCH=x86_64 MIN=10.15
           SAFE="-march=penryn -mno-avx -mno-avx2 -mno-fma" ;;
    *) echo "usage: $0 arm64|amd64" >&2; exit 2 ;;
esac
SDK=${EDEN_SDKROOT:?set EDEN_SDKROOT to the $ARCH SDK}
SYSROOT="$BUILD/sysroot-$ARCH"
OBJ="$BUILD/obj-services-$ARCH"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
GMAKE=$(command -v gmake || command -v make)
CC="$TC/clang --target=$TRIPLE --sysroot=$SDK -mmacos-version-min=$MIN --ld-path=$TC/ld64 -Wno-incompatible-sysroot $SAFE"
CC="$CC -L$SDK/usr/lib -L$SYSROOT/usr/lib -L$SYSROOT/usr/lib/system"
NINJA_TOOLS="${EDEN_NINJA_TOOLS:-$BUILD/ninja-$PRESET/tools}"
unset MACOSX_DEPLOYMENT_TARGET CFLAGS LDFLAGS
mkdir -p "$OBJ/mig" "$SYSROOT/usr/libexec"

place() { # FILE NAME
    codesign -s - --pagesize 4096 --force "$1"
    install -m 0755 "$1" "$SYSROOT/usr/libexec/$2"
    echo "staged /usr/libexec/$2"
}

for d in distnoted lsd pboard; do
    "$GMAKE" -C "$ROOT/CoreServices/$d" BUILD_DIR="$OBJ/$d" CC="$CC" \
        CFLAGS="-O2 -std=c11 -fblocks -MMD -MP" all
    place "$OBJ/$d/$d" "$d"
done

# shellcheck disable=SC2086
$CC -O2 -std=c11 -fblocks -o "$OBJ/cfprefsd" "$ROOT"/CoreServices/cfprefsd/{bplist,cfp_auth,store,main}.c
place "$OBJ/cfprefsd" cfprefsd

# shellcheck disable=SC2086
$CC -O2 -std=c11 -Wno-nullability-completeness -o "$OBJ/eden-auth" \
    "$ROOT/BSD/libexec/eden-auth/eden-auth.c"
place "$OBJ/eden-auth" eden-auth

# shellcheck disable=SC2086
$CC -O2 -std=c11 -Wno-nullability-completeness -o "$OBJ/eden-rootgrow" \
    -F"$SDK/System/Library/Frameworks" \
    "$ROOT/BSD/libexec/eden-rootgrow/eden-rootgrow.c" \
    -framework IOKit -framework CoreFoundation
place "$OBJ/eden-rootgrow" eden-rootgrow

# shellcheck disable=SC2086
$CC -O2 -std=c11 -Wno-nullability-completeness -I"$ROOT/CoreServices/cfprefsd" \
    -F"$SYSROOT/System/Library/Frameworks" -o "$OBJ/eden-wallpaper" \
    "$ROOT/BSD/libexec/eden-wallpaper/eden-wallpaper.c" \
    "$ROOT/CoreServices/cfprefsd/bplist.c" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation
place "$OBJ/eden-wallpaper" eden-wallpaper

# configd: this SDK's mig does not know UseSpecialReplyPort.
sc="$ROOT/Frameworks/SystemConfiguration" mig="$OBJ/mig"
grep -v UseSpecialReplyPort "$sc/config.defs" > "$mig/config.defs"
MIGCC="$TC/clang" "$TC/mig" -isysroot "$SDK" -I"$sc" -user "$mig/configUser.c" \
    -header "$mig/config.h" -server "$mig/configServer.c" -sheader "$mig/configServer.h" \
    "$mig/config.defs"
# shellcheck disable=SC2086
$CC -w -O2 -I"$sc" -I"$mig" -o "$OBJ/configd" "$ROOT/SysApps/configd/configd.c" \
    "$mig/configServer.c" -framework CoreFoundation -lSystem
place "$OBJ/configd" configd

"$GMAKE" -C "$ROOT/Services/securityd" ARCH="$ARCH" SDKROOT="$SDK" SYSROOT_DIR="$SYSROOT" \
    CC="$TC/clang --ld-path=$TC/ld64" OBJ_DIR="$OBJ/securityd" all
place "$OBJ/securityd/securityd" securityd

for d in airportd diskarbitrationd; do
    env MAKESYSPATH="$ROOT/BSD/share/mk" CC="$NINJA_TOOLS/cc" \
        CXX="$NINJA_TOOLS/cxx" TARGET_CLANG="$NINJA_TOOLS/cc" \
        bmake -C "$ROOT" TARGET_ARCH="$BSDARCH" ROOT_BINARY_DIR="$BUILD" SYSROOT_DIR="$SYSROOT" \
        MAKEOBJDIRPREFIX="$OBJ/obj" EDEN_SDKROOT="$SDK" HOST_CC=/usr/bin/clang \
        HOST_CXX=/usr/bin/clang++ SKIP_STAGE_DEPS=1 MAN= TOP_SUBDIR="CoreServices/$d" all
    place "$(find "$OBJ/obj" -type f -path "*/CoreServices/$d/$d" | head -1)" "$d"
done

# A launch file without its program would only make launchd retry forever.
for kind in LaunchDaemons LaunchAgents; do
    mkdir -p "$SYSROOT/System/Library/$kind"
    for f in "$ROOT/SystemLibrary/$kind"/*.plist; do
        prog=$(/usr/bin/python3 -c 'import plistlib, sys
p = plistlib.load(open(sys.argv[1], "rb"))
print(p.get("Program") or p["ProgramArguments"][0])' "$f")
        if [ -e "$SYSROOT$prog" ]; then
            install -m 0644 "$f" "$SYSROOT/System/Library/$kind/"
        else
            echo "note: no $prog; leaving out $(basename "$f")"
        fi
    done
done

EDEN_BUILD_DIR="$BUILD" /usr/bin/python3 "$ROOT/tools/stage-p7-fonts.py"
EDEN_BUILD_DIR="$BUILD" /usr/bin/python3 "$ROOT/tools/stage-system-symbols.py" --arch "$ARCH"
echo "BUILD-DESKTOP-SERVICES-PASS [$ARCH]"
