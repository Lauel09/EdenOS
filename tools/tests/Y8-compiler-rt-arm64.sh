#!/bin/sh
# Y8: compiler-rt arm64 slices compile against the ravyn SDK.
#
# Regression probe for the SDK arm64-header gap: the ravyn SDK lacked
# TargetConditionals arm64 support, arm/*.h, machine/_endian.h and
# libkern/arm/OSByteOrder.h, and carried a machine/arm/_types.h stub
# that shadowed arm/_types.h.  Upstream compiler-rt builds
# arm64/arm64e slices on every Darwin build; only
# os_version_check.c (cc_kext) and the tf builtins (via int_lib.h ->
# limits.h/stdint.h) include SDK headers, so only they failed.
#
# Builds those two TUs for arm64, arm64e and x86_64 against the built
# SDK and checks the Mach-O arch plus __isOSVersionAtLeast symbols.
#
# Usage: tools/tests/Y8-compiler-rt-arm64.sh [--sdk DIR] [--clang PATH]
# Defaults: ../build/.../ravynOS.sdk and the built toolchain clang.
# Exit: 0 = all pass, 1 = a check failed, 2 = prerequisites missing.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SDK=$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
CLANG=$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang
while [ $# -gt 0 ]; do
    case "$1" in
        --sdk) SDK=$2; shift ;;
        --clang) CLANG=$2; shift ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

CRT=$ROOT/Developer/Default.xctoolchain/llvm/compiler-rt/lib/builtins
[ -x "$CLANG" ] || { echo "SKIP: no clang at $CLANG (run tools/macbuild.sh --stage Developer)"; exit 2; }
[ -d "$SDK/usr/include" ] || { echo "SKIP: no built SDK at $SDK (run tools/macbuild.sh --stage Developer)"; exit 2; }
for h in arm/types.h arm/limits.h arm/_types.h machine/_endian.h libkern/arm/OSByteOrder.h; do
    [ -f "$SDK/usr/include/$h" ] || { echo "FAIL: SDK missing header $h"; exit 1; }
done

TMP=$(mktemp -d "${TMPDIR:-/tmp}/y8crt.XXXXXX")
trap 'rm -rf "$TMP"' EXIT HUP INT TERM
FAILS=0
check() { # arch source extra-flags... ; label=$1 arch=$2 src=$3; shift 3
    _label=$1; _arch=$2; _src=$3; shift 3
    _out=$TMP/$_label.o
    if "$CLANG" -target "$_arch-apple-macos10.7" -isysroot "$SDK" -fPIC "$@" -c "$CRT/$_src" -o "$_out" 2>"$TMP/err"; then
        _file=$(file "$_out" | sed 's/.*: //')
        case "$_file" in
            *"$_arch"*) printf '%-38s PASS %s\n' "$_label" "$_file" ;;
            *) printf '%-38s FAIL unexpected file type: %s\n' "$_label" "$_file"; FAILS=$((FAILS+1)) ;;
        esac
    else
        printf '%-38s FAIL compile: %s\n' "$_label" "$(grep -m1 'error:' "$TMP/err")"
        FAILS=$((FAILS+1))
    fi
}

for arch in arm64 arm64e x86_64; do
    check "os_version_check-$arch" "$arch" os_version_check.c -mkernel -DKERNEL_USE
    check "comparetf2-$arch" "$arch" comparetf2.c -I "$ROOT/Developer/Default.xctoolchain/llvm/compiler-rt/include"
done

for arch in arm64 arm64e x86_64; do
    _out=$TMP/os_version_check-$arch.o
    [ -f "$_out" ] || continue
    for sym in __isOSVersionAtLeast __isPlatformVersionAtLeast; do
        if nm "$_out" 2>/dev/null | grep -q " T _$sym"; then
            printf '%-38s PASS\n' "symbol-$sym-$arch"
        else
            printf '%-38s FAIL symbol missing\n' "symbol-$sym-$arch"; FAILS=$((FAILS+1))
        fi
    done
done

if [ "$FAILS" -eq 0 ]; then echo "Y8-compiler-rt-arm64: PASS"; exit 0; fi
echo "Y8-compiler-rt-arm64: FAIL ($FAILS checks)"
exit 1
