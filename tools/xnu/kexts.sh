#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Builds the arm64 kexts against the XNU tree that update.sh made.
#
# Usage: tools/xnu/kexts.sh <tag>      (after tools/xnu/update.sh <tag>)
#
# The kext makefiles find XNU at Kernel/xnu, so they run in a mirror of the
# checkout where that path is the patched tree. Everything is written under
# <build>/<tag>/kexts; the checkout and the normal SDK and sysroot are not.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd -P)
BUILD=$(cd "${XNU_BUILD_DIR:-$ROOT/../build}" && pwd -P)
TOOLS_BUILD=$(cd "${EDEN_BUILD_DIR:-$ROOT/../build}" && pwd -P)
TAG=${1:?usage: kexts.sh <tag>}
WORK=$BUILD/$TAG/work
EXPORT=$BUILD/$TAG/obj/EXPORT_HDRS
OUT=$BUILD/$TAG/kexts
DEV=$TOOLS_BUILD/Developer/Platforms/EdenOS.platform/Developer
[ -d "$EXPORT" ] || { echo "kexts.sh: run tools/xnu/update.sh $TAG first" >&2; exit 1; }

# SDK: a copy of the arm64 SDK with the headers of this kernel over it.
rm -rf "$OUT/sdk" "$OUT/src"
mkdir -p "$OUT/sdk" "$OUT/sysroot" "$OUT/tools"
cp -a "$DEV/SDKs/EdenOS-arm64.sdk/." "$OUT/sdk/"
XNU_BUILD_DIR="$BUILD" sh "$ROOT/tools/xnu/update.sh" "$TAG" --headers="$OUT/sdk" \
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
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' \
        "$(xcrun -f "$t")" > "$OUT/tools/$t"
    chmod +x "$OUT/tools/$t"
done
# One kext at a time, so that one failure does not hide the others.
EXT=$SRC/Kernel/Extensions
KEXTS=${KEXTS:-$(bmake -m "$ROOT/BSD/share/mk" -C "$EXT" TARGET_ARCH=arm64 -V SUBDIR)}
DEST=$OUT/sysroot/System/Library/Extensions
mkdir -p "$DEST"
failed=
for k in $KEXTS; do
    if env MAKESYSPATH="$ROOT/BSD/share/mk" CC="$OUT/tools/clang" CXX="$OUT/tools/clang++" \
        TARGET_CLANG="$OUT/tools/clang" \
        bmake -C "$SRC" -j"${JOBS:-3}" TARGET_ARCH=arm64 XNU_TARGET_12377=1 \
        ROOT_BINARY_DIR="$OUT/obj" MAKEOBJDIRPREFIX="$OUT/obj" \
        SYSROOT_DIR="$OUT/sysroot" EDEN_SDKROOT="$OUT/sdk" \
        HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
        LLVM_VERSION_MAJOR=17 LLVM_VERSION_MINOR=0 LLVM_VERSION_PATCH=6 LLVM_VERSION=17.0.6 \
        SKIP_STAGE_DEPS=1 TOP_SUBDIR="Kernel/Extensions/$k" all > "$OUT/$k.log" 2>&1; then
        find "$OUT/obj$EXT/$k" -name '*.kext' -prune -exec cp -R {} "$DEST/" \;
        echo "PASS $k"
    else
        failed="$failed $k"
        echo "FAIL $k (see $OUT/$k.log)"
    fi
done
echo "kexts: $DEST"
[ -z "$failed" ] || { echo "kexts.sh: failed:$failed" >&2; exit 1; }
