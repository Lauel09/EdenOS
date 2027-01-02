#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Builds the kexts against the XNU tree that update.sh made.
#
# Usage: tools/xnu/kexts.sh <tag> [--arch=x86_64]
#        (after tools/xnu/update.sh <tag> with the same architecture)
#
# The kext makefiles find XNU at Kernel/xnu, so they run in a mirror of the
# checkout where that path is the patched tree. Everything is written under
# <build>/<tag>/kexts; the checkout and the normal SDK and sysroot are not.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
BUILD=$(cd "${XNU_BUILD_DIR:-$ROOT/../build}" && pwd -P)
TOOLS_BUILD=$(cd "${EDEN_BUILD_DIR:-$ROOT/../build}" && pwd -P)
TAG=${1:?usage: kexts.sh <tag> [--arch=x86_64]}
case "${2:---arch=arm64}" in
    --arch=arm64) ARCH=arm64 SDKNAME=EdenOS-arm64 TARGET=aarch64-apple-darwin CONFIGDIR=RELEASE_ARM64_QEMU_VIRT SUFFIX= ;;
    --arch=x86_64) ARCH=x86_64 SDKNAME=EdenOS-amd64 TARGET=x86_64-apple-darwin CONFIGDIR=RELEASE_X86_64 SUFFIX=-x86_64 ;;
    *) echo "kexts.sh: unknown option: $2" >&2; exit 2 ;;
esac
WORK=$BUILD/$TAG/work
OBJ=$BUILD/$TAG/obj$SUFFIX
EXPORT=$OBJ/EXPORT_HDRS
OUT=$BUILD/$TAG/kexts$SUFFIX
DEV=$TOOLS_BUILD/Developer/Platforms/EdenOS.platform/Developer
[ -d "$EXPORT" ] || { echo "kexts.sh: run tools/xnu/update.sh $TAG --arch=$ARCH first" >&2; exit 1; }

# SDK: a copy of the SDK with the headers of this kernel over it.
rm -rf "$OUT/sdk" "$OUT/src"
mkdir -p "$OUT/sdk" "$OUT/sysroot" "$OUT/tools"
cp -a "$DEV/SDKs/$SDKNAME.sdk/." "$OUT/sdk/"
XNU_BUILD_DIR="$BUILD" sh "$ROOT/tools/xnu/update.sh" "$TAG" --headers="$OUT/sdk" --arch="$ARCH" \
    > "$OUT/headers.log" 2>&1 || { echo "kexts.sh: see $OUT/headers.log" >&2; exit 1; }

SRC=$OUT/src
mkdir -p "$SRC/Kernel"
for e in "$ROOT"/* "$ROOT"/.[!.]*; do
    name=${e##*/}
    case "$name" in Kernel | .git) continue ;; esac
    [ -e "$e" ] && ln -s "$e" "$SRC/$name"
done
for e in "$ROOT"/Kernel/*; do
    name=${e##*/}
    case "$name" in xnu | Extensions) continue ;; esac
    ln -s "$e" "$SRC/Kernel/$name"
done
cp -R "$ROOT/Kernel/Extensions" "$SRC/Kernel/Extensions"
ln -s "$WORK" "$SRC/Kernel/xnu"
mkdir -p "$OUT/obj$SRC/Kernel/xnu"
ln -sfn "$EXPORT" "$OUT/obj$SRC/Kernel/xnu/EXPORT_HDRS"
# The makefiles look for the linker under the binary root.
ln -sfn "$TOOLS_BUILD/Developer" "$OUT/obj/Developer"

# The kernel headers need Apple clang's type signature builtins, so the kexts
# are compiled with the Command Line Tools, like the kernel.
for t in clang clang++; do
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=%s "$@"\n' \
        "$(xcrun -f "$t")" "$TARGET" > "$OUT/tools/$t"
    chmod +x "$OUT/tools/$t"
done
# One kext at a time, so that one failure does not hide the others.
EXT=$SRC/Kernel/Extensions
ONLY=${KEXTS:-}
if [ -z "${KEXTS:-}" ]; then
    KEXTS=$(bmake -m "$ROOT/BSD/share/mk" -C "$EXT" TARGET_ARCH="$ARCH" -V SUBDIR)
    # EdenBacklight needs IOACPIFamily, which only the x86_64 list has.
    [ "$ARCH" = x86_64 ] || KEXTS="IOACPIFamily $KEXTS"
fi
DEST=$OUT/sysroot/System/Library/Extensions
# A full build starts empty: a driver that the tree no longer has would stay.
[ -n "${ONLY:-}" ] || rm -rf "$DEST"
mkdir -p "$DEST"
failed=
for k in $KEXTS; do
    if env MAKESYSPATH="$ROOT/BSD/share/mk" CC="$OUT/tools/clang" CXX="$OUT/tools/clang++" \
        TARGET_CLANG="$OUT/tools/clang" \
        bmake -C "$SRC" -j"${JOBS:-3}" TARGET_ARCH="$ARCH" XNU_TARGET_12377=1 \
        ROOT_BINARY_DIR="$OUT/obj" MAKEOBJDIRPREFIX="$OUT/obj" \
        SYSROOT_DIR="$OUT/sysroot" EDEN_SDKROOT="$OUT/sdk" \
        HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
        LLVM_VERSION_MAJOR=17 LLVM_VERSION_MINOR=0 LLVM_VERSION_PATCH=6 LLVM_VERSION=17.0.6 \
        SKIP_STAGE_DEPS=1 TOP_SUBDIR="Kernel/Extensions/$k" all > "$OUT/$k.log" 2>&1; then
        # The bundles that Kernel/Extensions/Makefile installs.
        case "$k" in
            IOGraphics) name=IOGOPFramebuffer ;;
            IOSurface) name=IOSurfaceRoot ;;
            *) name=$k ;;
        esac
        rm -rf "${DEST:?}/$name.kext"
        cp -R "$OUT/obj$EXT/$k/$name.kext" "$DEST/"
        [ "$k" != hfs ] || cp -R "$OUT/obj$EXT/hfs/hfs_encodings/hfs_encodings.kext" "$DEST/"
        echo "PASS $k"
    else
        failed="$failed $k"
        echo "FAIL $k (see $OUT/$k.log)"
    fi
done
echo "kexts: $DEST"
[ -z "$failed" ] || { echo "kexts.sh: failed:$failed" >&2; exit 1; }
# System.kext: the build leaves the symbol set binaries beside its bundles.
CONFIG=$OBJ/$CONFIGDIR/config
# The kernel and the kexts pass structs and function tables to each other;
# their DWARF has to agree on the layouts.
/usr/bin/python3 -I "$ROOT/tools/xnu/check-kext-abi.py" \
    "$OBJ/$CONFIGDIR"/kernel*.dSYM/Contents/Resources/DWARF/kernel* \
    "$OUT/obj" "$ARCH"
rm -rf "$OUT/System.kext"
cp -R "$CONFIG/System.kext" "$OUT/System.kext"
for p in "$OUT/System.kext/PlugIns"/*.kext; do
    name=${p##*/}
    name=${name%.kext}
    [ ! -f "$CONFIG/$name.symbolset" ] || cp "$CONFIG/$name.symbolset" "$p/$name"
done
# The x86_64 loader reads the kext bundles itself, so there is no kernelcache;
# check instead that every kext import is exported, that every library
# dependency resolves by the kernel's version rules and that the kernel's own
# linker links every kext.
if [ "$ARCH" = x86_64 ]; then
    cp -R "$OUT/System.kext" "$DEST/"
    sh "$ROOT/tools/tests/HB-P1-HW-6-kext-symbols-gate.sh" "$DEST" "$DEST/System.kext"
    /usr/bin/python3 -I "$ROOT/tools/xnu/check-kext-deps.py" "$BUILD/$TAG/work" \
        "$DEST" x86_64 "$OBJ/kernel"
    /usr/bin/python3 -I "$ROOT/tools/xnu/kxld-test/run.py" "$BUILD/$TAG/work" \
        "$DEST" "$OBJ/kernel"
    exit 0
fi
# Linking the kernelcache checks that the kernel exports what the kexts use.
/usr/bin/python3 -I "$ROOT/tools/image/kcgen.py" --kernel "$BUILD/$TAG/obj/kernel.release.qemu_virt" \
    --kext-dir "$DEST" --library-kext "$OUT/System.kext" \
    --format coalesced --out "$OUT/kernelcache" --manifest "$OUT/kernelcache.manifest.json"
echo "kernelcache: $OUT/kernelcache"
