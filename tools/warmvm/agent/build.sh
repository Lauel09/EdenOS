#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD="$ROOT/../build"
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang"
SDK="$( (CDPATH= cd -P -- "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
SYSROOT="${WARMVM_SYSROOT:-$BUILD/sysroot-arm64}"
OUT="$ROOT/out/H2/warmvm-agent"
mkdir -p "$ROOT/out/H2"
"$TC" -arch arm64 --sysroot="$SDK" -mmacos-version-min=10.15 -O2 -Wall -Wextra -Wno-unused-parameter -o "$OUT" "$ROOT/tools/warmvm/agent/warmvm-agent.c"
echo "warmvm-agent built: $OUT"
case "${1:-}" in
    --install)
        mkdir -p "$SYSROOT/usr/libexec"
        cp "$OUT" "$SYSROOT/usr/libexec/warmvm-agent"
        chmod 755 "$SYSROOT/usr/libexec/warmvm-agent"
        echo "warmvm-agent installed: $SYSROOT/usr/libexec/warmvm-agent (caller must hold coord/buildlock)"
        ;;
    "") ;;
    *) echo "unknown arg: $1" >&2; exit 2 ;;
esac
