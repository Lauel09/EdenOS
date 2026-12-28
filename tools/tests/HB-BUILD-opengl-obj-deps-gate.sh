#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Host-only gate: repeated clean parallel OpenGL-only builds on arm64 and amd64
# proving every object waits for _copy_headers (no header-copy race).
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/../build" && pwd -P)}"
ROUNDS="${OPENGL_GATE_ROUNDS:-5}"
JOBS="${OPENGL_GATE_JOBS:-10}"

FAILS=0
PASS=0
pass() { PASS=$((PASS + 1)); echo "PASS: $1"; }
fail() { FAILS=$((FAILS + 1)); echo "FAIL: $1"; }

_tmp=$(mktemp -d "${TMPDIR:-/tmp}/hb-opengl-deps-XXXXXX")
trap 'rm -rf "$_tmp"' EXIT INT TERM

echo "=== HB-BUILD-opengl-obj-deps-gate (build=$BUILD, rounds=$ROUNDS, jobs=$JOBS) ==="

if grep -Eq '^OpenGL\.o[[:space:]]+gl_dispatch\.o:[[:space:]]+\$\{FRAMEWORK_DIR\}[[:space:]]+_copy_headers$' "$ROOT/Frameworks/OpenGL/Makefile" && \
   ! grep -Eq '^gl_dispatch\.o:' "$ROOT/Frameworks/OpenGL/Makefile"; then
    pass "Frameworks/OpenGL/Makefile makes OpenGL.o and gl_dispatch.o wait for _copy_headers"
else
    fail "Frameworks/OpenGL/Makefile does not declare both objects depending on _copy_headers"
fi

for arch in arm64 x86_64; do
    if [ "$arch" = arm64 ]; then
        preset=arm64
        sys="$BUILD/sysroot-arm64"
        sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    else
        preset=x86_64
        sys="$BUILD/sysroot-amd64"
        sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
    fi
    cc="$BUILD/ninja-$preset/tools/cc"
    cxx="$BUILD/ninja-$preset/tools/cxx"
    if [ ! -x "$cc" ] || [ ! -x "$cxx" ] || [ ! -d "$sdk/usr/include" ] || [ ! -d "$sys/usr/lib" ]; then
        fail "OpenGL gate prerequisites missing for $arch (cc=$cc sdk=$sdk sys=$sys)"
        continue
    fi
    round=1
    while [ "$round" -le "$ROUNDS" ]; do
        obj="$_tmp/obj-$preset-r$round"
        log="$_tmp/build-$preset-r$round.log"
        rm -rf "$obj"
        mkdir -p "$obj"
        if MAKESYSPATH="$ROOT/BSD/share/mk" \
           MAKEOBJDIRPREFIX="$obj" CC="$cc" CXX="$cxx" TARGET_CLANG="$cc" \
           bmake -C "$ROOT" -j"$JOBS" TARGET_ARCH="$arch" ROOT_BINARY_DIR="$BUILD" \
               SYSROOT_DIR="$sys" EDEN_SDKROOT="$sdk" MAKEOBJDIRPREFIX="$obj" \
               HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
               SKIP_STAGE_DEPS=1 TOP_SUBDIR=Frameworks FMWK_SUBDIR=OpenGL Frameworks \
               >"$log" 2>&1; then
            if grep -qi 'eglplatform.h.*file not found\|fatal error:' "$log"; then
                fail "OpenGL clean parallel build $arch round $round hit header/compile error"
                tail -n 20 "$log" | sed 's/^/  /'
                round=$((round + 1))
                continue
            fi
            pass "OpenGL clean parallel build $arch round $round succeeded"
        else
            fail "OpenGL clean parallel build $arch round $round failed"
            tail -n 20 "$log" | sed 's/^/  /'
        fi
        round=$((round + 1))
    done
done

echo "SUMMARY: PASS=$PASS FAILS=$FAILS"
[ "$FAILS" -eq 0 ]
