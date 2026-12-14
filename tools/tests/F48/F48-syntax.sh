#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Syntax-check one source file with the same flags the framework build uses.
# usage: F48-syntax.sh <component-dir> <source-file>
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F48}
SDK=${SDK:-$ROOT/out/F48/sdk}
component=$1
source=$2
objdir=$(mktemp -d "${TMPDIR:-/tmp}/f48syn.XXXXXX")
trap 'rm -rf "$objdir"' EXIT

cmd=$(MAKESYSPATH=$ROOT/BSD/share/mk MAKEOBJDIRPREFIX=$objdir bmake -C "$ROOT/$component" -n \
    TARGET_ARCH=arm64 ROOT_BINARY_DIR=$BUILD SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK \
    CC=$BUILD/ninja-arm64-F48/tools/cc HOST_CC=/usr/bin/clang SKIP_STAGE_DEPS=1 2>/dev/null \
    | grep -m1 -- "-c ${source} " || true)
if [ -z "$cmd" ]; then
    echo "F48-syntax: no command for $source" >&2
    exit 2
fi
cd "$ROOT/$component"
eval "$cmd -fsyntax-only"
echo "F48-syntax: OK $source"
