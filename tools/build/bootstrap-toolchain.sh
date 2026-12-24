#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# bootstrap-toolchain.sh BUILD_DIR -- make sure the in-tree toolchain exists
# before CMake configures. Order: already installed, adopt a pre-rename
# toolchain, fetch a prebuilt bundle, build from source (hours).

set -eu

[ $# -eq 1 ] || { echo "usage: $0 BUILD_DIR" >&2; exit 2; }
REPO=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
mkdir -p "$1"
BUILD_DIR=$(CDPATH= cd -- "$1" && pwd -P)
PLATFORMS=$BUILD_DIR/Developer/Platforms
CLANG=Developer/Toolchains/Default.xctoolchain/usr/bin/clang

# An x86_64 compiler on an Apple silicon host hangs every build when Rosetta stops answering.
sh "$REPO/tools/fleet/host-clang.sh" "$BUILD_DIR" || true

[ -x "$PLATFORMS/EdenOS.platform/$CLANG" ] && exit 0

# Build trees from before the ravynOS -> EdenOS rename.
if [ -x "$PLATFORMS/ravynOS.platform/$CLANG" ]; then
    echo "eden-bootstrap: adopting toolchain from ravynOS.platform"
    new=$PLATFORMS/EdenOS.platform
    # A failed configure may have left empty directories behind.
    if [ -d "$new" ] && [ ! -L "$new" ]; then
        find "$new" -depth -type d -exec rmdir {} \; 2>/dev/null || true
    fi
    if [ ! -e "$new" ]; then
        ln -s ravynOS.platform "$new"
    else
        mkdir -p "$new/Developer"
        ln -s ../../ravynOS.platform/Developer/Toolchains "$new/Developer/Toolchains"
    fi
    [ -x "$new/$CLANG" ] && exit 0
    echo "eden-bootstrap: could not link the old toolchain into $new" >&2
    exit 1
fi

if sh "$REPO/tools/fetch-toolchain.sh" --build-dir "$BUILD_DIR"; then
    [ -x "$PLATFORMS/EdenOS.platform/$CLANG" ] && exit 0
fi

echo "eden-bootstrap: no prebuilt toolchain; building from source (this takes hours)"
if [ "$(uname -s)" = Darwin ]; then
    EDEN_BUILD_DIR=$BUILD_DIR sh "$REPO/tools/macbuild.sh" --stage Developer
else
    (cd "$REPO" && MAKESYSPATH=$REPO/BSD/share/mk bmake ROOT_BINARY_DIR="$BUILD_DIR" Developer)
fi
[ -x "$PLATFORMS/EdenOS.platform/$CLANG" ] || {
    echo "eden-bootstrap: toolchain still missing under $PLATFORMS" >&2
    exit 1
}
