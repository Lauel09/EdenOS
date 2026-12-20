#!/bin/sh
# Build the AArch64 UEFI loader (tools/bootloader/uefi_stub_arm64.c).
#
#   ./build-arm64.sh [-o PATH] [--clean] [-q]
#
# Mirror of build.sh for aarch64: clang + lld-link -machine:arm64, or zig cc
# as fallback (zig ships a COFF linker on hosts without lld-link).
#
# Environment:
#   CC       C compiler to use (with LD, skips detection)
#   LD       COFF linker (default lld-link when CC is clang)
#   ZIG      zig binary to use instead of detecting one
#   OUT      output path (default ./BOOTAA64.EFI)
#   QUIET=1  print only errors
#
# Exit status: 0 built, 1 build failed, 2 no usable toolchain.

set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
OUT=${OUT:-"$HERE/BOOTAA64.EFI"}
QUIET=${QUIET:-0}
SRC="$HERE/uefi_stub_arm64.c"
OBJ="$HERE/uefi_stub_arm64.o"
CSRC="$HERE/edenboot_common.c"
COBJ="$HERE/edenboot_common_arm64.o"
HND="$HERE/xnu_handoff_arm64.S"
HNDO="$HERE/xnu_handoff_arm64.o"

clean=0
while [ $# -gt 0 ]; do
    case $1 in
        -o|--output) OUT=$2; shift ;;
        --clean)     clean=1 ;;
        -q|--quiet)  QUIET=1 ;;
        -h|--help)   sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *)           printf 'build: unknown option: %s\n' "$1" >&2; exit 2 ;;
    esac
    shift
done

say() {
    [ "$QUIET" = 1 ] && return 0
    printf '%s\n' "$*"
}

have() { command -v "$1" >/dev/null 2>&1; }

if [ "$clean" = 1 ]; then
    rm -f "$OUT" "$OBJ" "$COBJ" "$HNDO" "${OUT%.*}.pdb"
    say "build: cleaned $OUT"
    exit 0
fi

[ -f "$SRC" ] || { printf 'build: missing %s\n' "$SRC" >&2; exit 1; }

_outdir=$(dirname -- "$OUT")
[ -d "$_outdir" ] || mkdir -p "$_outdir" || {
    printf 'build: cannot create %s\n' "$_outdir" >&2
    exit 1
}

find_zig() {
    if [ -n "${ZIG:-}" ] && [ -x "${ZIG}" ]; then
        printf '%s\n' "$ZIG"
        return 0
    fi
    if have zig; then
        command -v zig
        return 0
    fi
    if have python3; then
        dir=$(python3 -c 'import os, ziglang; print(os.path.dirname(ziglang.__file__))' 2>/dev/null) || true
        if [ -n "${dir:-}" ] && [ -x "$dir/zig" ]; then
            printf '%s\n' "$dir/zig"
            return 0
        fi
    fi
    return 1
}

# AArch64 has no red zone, so -mno-red-zone is not passed (clang rejects it
# as an unknown argument for this target on some releases).
COMMON_FLAGS="-ffreestanding -fno-stack-protector -fno-builtin
 -fshort-wchar -O2 -Wall -Wextra -Wno-unused-parameter"

if [ -n "${CC:-}" ] && [ -n "${LD:-}" ]; then
    toolchain=explicit
elif have clang && have lld-link; then
    CC=clang
    LD=lld-link
    toolchain=clang-lld-link
else
    CC=
    LD=
    toolchain=
fi

if [ -n "${toolchain:-}" ]; then
    say "build: $toolchain ($CC + $LD)"
    # shellcheck disable=SC2086  # deliberate word splitting of the flag list
    "$CC" -target aarch64-unknown-windows $COMMON_FLAGS -c -o "$OBJ" "$SRC" ||
        { printf 'build: compilation failed\n' >&2; exit 1; }
    "$CC" -target aarch64-unknown-windows $COMMON_FLAGS -c -o "$COBJ" "$CSRC" ||
        { printf 'build: common compilation failed\n' >&2; exit 1; }
    "$CC" -target aarch64-unknown-windows $COMMON_FLAGS -c -o "$HNDO" "$HND" ||
        { printf 'build: asm compilation failed\n' >&2; exit 1; }
    "$LD" -machine:arm64 -subsystem:efi_application -entry:EfiMain \
        -nodefaultlib -nxcompat:no -out:"$OUT" "$OBJ" "$COBJ" "$HNDO" ||
        { printf 'build: link failed\n' >&2; exit 1; }
    rm -f "$OBJ" "$COBJ" "$HNDO"
else
    ZIG_BIN=$(find_zig) || ZIG_BIN=
    if [ -z "$ZIG_BIN" ]; then
        printf 'build: no PE toolchain found.\n' >&2
        printf '  install clang + lld (Xcode, LLVM, or apt install clang lld),\n' >&2
        printf '  or a zig binary (pip install ziglang) as a fallback.\n' >&2
        exit 2
    fi
    say "build: zig ($ZIG_BIN)"
    # shellcheck disable=SC2086
    "$ZIG_BIN" cc -target aarch64-windows $COMMON_FLAGS -c -o "$OBJ" "$SRC" ||
        { printf 'build: compilation failed\n' >&2; exit 1; }
    "$ZIG_BIN" cc -target aarch64-windows $COMMON_FLAGS -c -o "$COBJ" "$CSRC" ||
        { printf 'build: common compilation failed\n' >&2; exit 1; }
    "$ZIG_BIN" cc -target aarch64-windows $COMMON_FLAGS -c -o "$HNDO" "$HND" ||
        { printf 'build: asm compilation failed\n' >&2; exit 1; }
    "$ZIG_BIN" cc -target aarch64-windows -nostdlib \
        -Wl,/subsystem:efi_application -o "$OUT" "$OBJ" "$COBJ" "$HNDO" ||
        { printf 'build: link failed\n' >&2; exit 1; }
    rm -f "${OUT%.*}.pdb" "$OBJ" "$COBJ" "$HNDO"
fi

[ -f "$OUT" ] || { printf 'build: linker produced no %s\n' "$OUT" >&2; exit 1; }

if have python3 && [ -f "$HERE/../image/pe.py" ]; then
    python3 "$HERE/../image/pe.py" "$OUT" --require-subsystem 10 -q ||
        { printf 'build: %s is not a PE32+ EFI application\n' "$OUT" >&2; exit 1; }
fi

size=$(wc -c < "$OUT" | tr -d ' ')
say "build: wrote $OUT ($size bytes)"
