#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# eden-sdk-guard.sh SDKROOT EXPECTED_ARCH LABEL
# Validate that an EdenOS SDK belongs to EXPECTED_ARCH (arm64|aarch64|amd64|x86_64)
# using only the SDK directory name and the architecture of its libSystem.
# Exit 0: SDK matches; exit 2: SDK missing (prints a note so callers may skip
# SDK staging when build order allows it); exit 1: wrong-arch/invalid SDK
# (prints a clear error; callers must fail, never skip silently).

set -u

sdkroot=${1:-}
expected=${2:-}
label=${3:-EdenOS build}

case "$expected" in
    arm64|aarch64) expected=arm64 ;;
    amd64|x86_64) expected=x86_64 ;;
    *)
        echo "error: $label: unsupported expected SDK arch '$expected'" >&2
        exit 1
        ;;
esac

if [ -z "$sdkroot" ] || [ ! -d "$sdkroot" ]; then
    echo "note: $label: SDK ${sdkroot:-<empty>} missing; skipping SDK staging" >&2
    exit 2
fi

sdk_real=$(CDPATH= cd -- "$sdkroot" 2>/dev/null && pwd -P) || {
    echo "error: $label: cannot resolve SDK path '$sdkroot'" >&2
    exit 1
}
base=${sdk_real##*/}

name_ok=0
case "$expected" in
    arm64)
        case "$base" in
            *arm64*|*aarch64*) name_ok=1 ;;
        esac
        ;;
    x86_64)
        case "$base" in
            *amd64*|*x86_64*) name_ok=1 ;;
        esac
        ;;
esac
if [ "$name_ok" != 1 ]; then
    echo "error: $label: wrong-arch SDK '$sdkroot' (resolved '$sdk_real'): directory name does not match $expected" >&2
    exit 1
fi

lib=""
for cand in "$sdkroot/usr/lib/libSystem.B.dylib" "$sdkroot/usr/lib/libSystem.dylib"; do
    if [ -f "$cand" ]; then
        lib=$cand
        break
    fi
done
if [ -z "$lib" ]; then
    echo "error: $label: SDK '$sdkroot' has no libSystem.B.dylib/libSystem.dylib; cannot verify $expected architecture" >&2
    exit 1
fi

if command -v lipo >/dev/null 2>&1; then
    archs=$(lipo -archs "$lib" 2>/dev/null || true)
else
    archs=$(file -b "$lib" 2>/dev/null || true)
fi

arch_ok=0
case "$expected" in
    arm64)
        case " $archs " in
            *" arm64 "*|*" arm64e "*) arch_ok=1 ;;
        esac
        ;;
    x86_64)
        case " $archs " in
            *" x86_64 "*) arch_ok=1 ;;
        esac
        ;;
esac
if [ "$arch_ok" != 1 ]; then
    echo "error: $label: wrong-arch SDK '$sdkroot': libSystem archs '${archs:-unknown}' do not match expected $expected" >&2
    exit 1
fi

exit 0
