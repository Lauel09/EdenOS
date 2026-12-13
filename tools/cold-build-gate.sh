#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Single-command cold-build + boot gate for EdenOS (arm64).
#
# Wipes ../build/sysroot-arm64, ravynOS-arm64.sdk, and the Ninja build dir
# (preserving ../build/ccache and Default.xctoolchain), builds everything
# in one command via CMake + Ninja + ccache, and boots tools/tests/A64-ladder.sh
# asserting R1-R9 PASS.
#
# Usage:
#   tools/cold-build-gate.sh [--skip-boot]

set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SKIP_BOOT=0
for arg in "$@"; do
    case "$arg" in
        --skip-boot) SKIP_BOOT=1 ;;
        *) echo "usage: $0 [--skip-boot]" >&2; exit 2 ;;
    esac
done

echo "==> cold-build-gate: wiping sysroot-arm64, ravynOS-arm64.sdk, and ninja-arm64 (keeping ccache + toolchain)"
rm -rf "$BUILD/sysroot-arm64" \
       "$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
       "$BUILD/ninja-arm64"

cd "$ROOT"
export CCACHE_DIR="${EDEN_CCACHE_DIR:-$BUILD/ccache}"
export CCACHE_BASEDIR="$(dirname "$ROOT")"
export CCACHE_SLOPPINESS="time_macros,include_file_mtime,pch_defines,file_stat_matches"
export CCACHE_MAXSIZE="${EDEN_CCACHE_MAXSIZE:-20G}"
mkdir -p "$CCACHE_DIR"

start=$(date +%s)
echo "==> cold-build-gate: cmake --preset arm64"
cmake --preset arm64

echo "==> cold-build-gate: cmake --build --preset arm64 --target sysroot"
cmake --build --preset arm64 --target sysroot

elapsed=$(( $(date +%s) - start ))
echo "==> cold-build-gate: cold build succeeded in ${elapsed}s"

if command -v ccache >/dev/null 2>&1; then
    CCACHE_DIR="$BUILD/ccache" ccache -s | grep -E 'Hits:|Misses:|Cache size' || true
fi

if [ "$SKIP_BOOT" = 0 ]; then
    echo "==> cold-build-gate: running tools/tests/A64-ladder.sh"
    sh "$ROOT/tools/tests/A64-ladder.sh"
fi
