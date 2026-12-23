#!/bin/sh
# Build the UEFI loader skeleton (tools/bootloader/uefi_stub.c).
#
#   ./build.sh [-o PATH] [--clean] [-q]
#
# A UEFI application is a PE32+ executable with an EFI subsystem and no CRT.
# The canonical toolchain is clang + lld-link; on hosts that have neither (a
# bare Linux container, this sandbox) a `zig` binary provides the same clang
# front end and a COFF linker, so the loader can still be built and its PE
# headers checked.  Both paths are exercised: CI uses clang/lld-link, and
# tools/tests/run-tests.sh builds with whatever it finds.
#
# Environment:
#   CC       C compiler to use (with LD, skips detection)
#   LD       COFF linker (default lld-link when CC is clang)
#   ZIG      zig binary to use instead of detecting one
#   OUT      output path (default ./BOOTX64.EFI)
#   QUIET=1  print only errors
#
# Exit status: 0 built, 1 build failed, 2 no usable toolchain.

set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
OUT=${OUT:-"$HERE/BOOTX64.EFI"}
QUIET=${QUIET:-0}
SRC="$HERE/uefi_stub.c"
CSRC="$HERE/edenboot_common.c"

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
    rm -f "$OUT" "${OUT%.*}.pdb" \
        "$HERE/uefi_stub.o" "$HERE/edenboot_common_x64.o" "$HERE/xnu_handoff.o"
    say "build: cleaned $OUT"
    exit 0
fi

[ -f "$SRC" ] || { printf 'build: missing %s\n' "$SRC" >&2; exit 1; }

# `-o out/stage/BOOTX64.EFI` is the documented way to build into a staging tree
# that does not exist yet; lld then failed with "cannot open output file", which
# read like a linker problem rather than a missing directory.
_outdir=$(dirname -- "$OUT")
[ -d "$_outdir" ] || mkdir -p "$_outdir" || {
    printf 'build: cannot create %s\n' "$_outdir" >&2
    exit 1
}

WORKDIR=$(mktemp -d "${TMPDIR:-/tmp}/eden-boot-x64.XXXXXX") || {
    printf 'build: cannot create temp work dir\n' >&2
    exit 1
}
trap 'rm -rf "$WORKDIR"' EXIT

OBJ="$WORKDIR/uefi_stub.o"
COBJ="$WORKDIR/edenboot_common_x64.o"
HNDO="$WORKDIR/xnu_handoff.o"

find_eden_llvm_bin() {
    _build_dir="${EDEN_BUILD_DIR:-$HERE/../../../build}"
    for _plat in EdenOS.platform ravynOS.platform; do
        _tc_bin="$_build_dir/Developer/Platforms/$_plat/Developer/Toolchains/Default.xctoolchain/usr/bin"
        if [ -x "$_tc_bin/clang" ] && [ -x "$_tc_bin/lld-link" ]; then
            printf '%s\n' "$_tc_bin"
            return 0
        fi
    done
    return 1
}

find_brew_llvm_bin() {
    _brew=""
    if have brew; then
        _brew=$(command -v brew)
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        _brew=/opt/homebrew/bin/brew
    elif [ -x /usr/local/bin/brew ]; then # probe
        _brew=/usr/local/bin/brew
    fi
    [ -n "$_brew" ] || return 1
    _llvm_pfx=$("$_brew" --prefix llvm 2>/dev/null || true)
    if [ -n "$_llvm_pfx" ] && [ -x "$_llvm_pfx/bin/clang" ] && [ -x "$_llvm_pfx/bin/lld-link" ]; then
        printf '%s\n' "$_llvm_pfx/bin"
        return 0
    fi
    return 1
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
    # `pip install ziglang` ships a complete zig; it is how the pipeline gets
    # a PE linker onto a host with no system LLVM.
    if have python3; then
        dir=$(python3 -c 'import os, ziglang; print(os.path.dirname(ziglang.__file__))' 2>/dev/null) || true
        if [ -n "${dir:-}" ] && [ -x "$dir/zig" ]; then
            printf '%s\n' "$dir/zig"
            return 0
        fi
    fi
    return 1
}

# -mno-red-zone is mandatory: firmware may use the red zone with interrupts
# enabled.  -fshort-wchar makes CHAR16 a real 16-bit wchar_t.
# -mno-avx -mno-avx2 -mno-fma keeps BOOTX64.EFI safe on pre-AVX x86_64 CPUs
# and UEFI firmware where XCR0/XSAVE may not be enabled.
COMMON_FLAGS="-ffreestanding -fno-stack-protector -fno-builtin -mno-red-zone
 -mno-avx -mno-avx2 -mno-fma -fshort-wchar -O2 -Wall -Wextra -Wno-unused-parameter"

if [ -n "${CC:-}" ] && [ -n "${LD:-}" ]; then
    toolchain=explicit
elif have clang && have lld-link; then
    CC=clang
    LD=lld-link
    toolchain=clang-lld-link
elif _llvm_bin=$(find_eden_llvm_bin); then
    CC="$_llvm_bin/clang"
    LD="$_llvm_bin/lld-link"
    toolchain=eden-toolchain
elif _llvm_bin=$(find_brew_llvm_bin); then
    CC="$_llvm_bin/clang"
    LD="$_llvm_bin/lld-link"
    toolchain=brew-llvm
else
    CC=
    LD=
    toolchain=
fi

if [ -n "${toolchain:-}" ]; then
    say "build: $toolchain ($CC + $LD)"
    # shellcheck disable=SC2086  # deliberate word splitting of the flag list
    "$CC" -target x86_64-unknown-windows $COMMON_FLAGS -c -o "$OBJ" "$SRC" ||
        { printf 'build: compilation failed\n' >&2; exit 1; }
    "$CC" -target x86_64-unknown-windows $COMMON_FLAGS -c -o "$COBJ" "$CSRC" ||
        { printf 'build: common compilation failed\n' >&2; exit 1; }
    if [ -f "$HERE/xnu_handoff.S" ]; then
        "$CC" -target x86_64-unknown-windows $COMMON_FLAGS -c -o "$HNDO" "$HERE/xnu_handoff.S" ||
            { printf 'build: asm compilation failed\n' >&2; exit 1; }
    fi
    # The subsystem is spelled by name: newer lld-link releases reject the
    # numeric 10 ("unknown subsystem: 10"), which is how the first CI run of
    # this script failed.
    if [ -f "$HNDO" ]; then
        "$LD" -machine:x64 -subsystem:efi_application -entry:EfiMain \
            -nodefaultlib -nxcompat:no -out:"$OUT" "$OBJ" "$COBJ" "$HNDO" ||
            { printf 'build: link failed\n' >&2; exit 1; }
    else
        "$LD" -machine:x64 -subsystem:efi_application -entry:EfiMain \
            -nodefaultlib -nxcompat:no -out:"$OUT" "$OBJ" "$COBJ" ||
            { printf 'build: link failed\n' >&2; exit 1; }
    fi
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
    "$ZIG_BIN" cc -target x86_64-windows $COMMON_FLAGS -c -o "$OBJ" "$SRC" ||
        { printf 'build: compilation failed\n' >&2; exit 1; }
    "$ZIG_BIN" cc -target x86_64-windows $COMMON_FLAGS -c -o "$COBJ" "$CSRC" ||
        { printf 'build: common compilation failed\n' >&2; exit 1; }
    if [ -f "$HERE/xnu_handoff.S" ]; then
        "$ZIG_BIN" cc -target x86_64-windows $COMMON_FLAGS -c -o "$HNDO" "$HERE/xnu_handoff.S" ||
            { printf 'build: asm compilation failed\n' >&2; exit 1; }
    fi
    # zig's COFF linker wants the subsystem spelled out and takes the default
    # entry symbol EfiMain; /entry: is not accepted.
    if [ -f "$HNDO" ]; then
        "$ZIG_BIN" cc -target x86_64-windows -nostdlib \
            -Wl,/subsystem:efi_application -o "$OUT" "$OBJ" "$COBJ" "$HNDO" ||
            { printf 'build: link failed\n' >&2; exit 1; }
    else
        "$ZIG_BIN" cc -target x86_64-windows -nostdlib \
            -Wl,/subsystem:efi_application -o "$OUT" "$OBJ" "$COBJ" ||
            { printf 'build: link failed\n' >&2; exit 1; }
    fi
    # zig's COFF linker always writes a .pdb next to the image; it is a build
    # artefact of no use to firmware and must not land in the repository.
    rm -f "${OUT%.*}.pdb"
fi

[ -f "$OUT" ] || { printf 'build: linker produced no %s\n' "$OUT" >&2; exit 1; }

# The build is only useful if the result is what firmware will accept; say so
# here rather than discovering it as a boot timeout.
if have python3 && [ -f "$HERE/../image/pe.py" ]; then
    python3 "$HERE/../image/pe.py" "$OUT" --require-subsystem 10 -q ||
        { printf 'build: %s is not a PE32+ EFI application\n' "$OUT" >&2; exit 1; }
fi

size=$(wc -c < "$OUT" | tr -d ' ')
say "build: wrote $OUT ($size bytes)"
