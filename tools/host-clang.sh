#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# host-clang.sh [BUILD_DIR] -- Keep the toolchain compiler native to an Apple silicon host.
#
# An x86_64 clang on an arm64 Mac runs under Rosetta. When the Rosetta service stops answering,
# every compile waits forever and cannot be killed. If the toolchain's clang-17 is an x86_64
# program and the build folder holds the arm64 build of it (llvm-arm64), point the toolchain at
# that one. The default target stays x86_64, so builds that name no target get the same output.
# A toolchain that already uses llvm-arm64 gets the same default target if it is missing: without
# it, amd64 steps that name no target silently produce arm64 code.
#
# This never starts the compiler, so it cannot hang itself. Default BUILD_DIR: ../build.
set -eu

[ "$(uname -s)" = Darwin ] || exit 0
# audit:allow (detects Apple Silicon host to avoid Rosetta clang hangs)
[ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" = 1 ] || exit 0

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD=$(CDPATH= cd -- "${1:-$ROOT/../build}" && pwd -P)
BIN="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
NATIVE="$BUILD/llvm-arm64/bin"
is_arch() { /usr/bin/lipo -archs "$1" 2>/dev/null | grep -qw "$2"; }

keep_target() {
    for n in clang clang++ clang-cpp; do
        [ -e "$NATIVE/$n.cfg" ] && continue
        echo "--target=x86_64-apple-darwin" > "$NATIVE/$n.cfg"
        echo "host-clang: $NATIVE/$n now targets x86_64 by default"
    done
}

[ -e "$BIN/clang-17" ] || exit 0
if is_arch "$BIN/clang-17" arm64; then
    if [ "$BIN/clang-17" -ef "$NATIVE/clang-17" ]; then keep_target; fi
    exit 0
fi
is_arch "$BIN/clang-17" x86_64 || exit 0
if ! is_arch "$NATIVE/clang-17" arm64; then
    echo "host-clang: $BIN/clang-17 is x86_64 and needs Rosetta; no arm64 build in $NATIVE" >&2
    exit 1
fi

keep_target
[ -L "$BIN/clang-17" ] || cp -cp "$BIN/clang-17" "$BIN/clang-17.x86_64"
# Rename over the old link, so that a running build always finds a compiler
ln -s ../../../../../../../../llvm-arm64/bin/clang-17 "$BIN/.clang-17.$$"
mv -fh "$BIN/.clang-17.$$" "$BIN/clang-17"
is_arch "$BIN/clang-17" arm64 || { echo "host-clang: could not switch $BIN/clang-17" >&2; exit 1; }
echo "host-clang: $BIN/clang-17 is now the native arm64 build"
