#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Build PureDarwin's xnu-loader, with the EdenOS changes, as an x86_64 BOOTX64.EFI.
# The same tools as ../build.sh (clang + lld-link); gnu-efi is vendored in gnu-efi/
# and compiled here, so nothing has to be installed.
#
#   ./build.sh [-o PATH] [-q]
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
OUT=$HERE/BOOTX64.EFI
QUIET=0
while [ $# -gt 0 ]; do
    case $1 in
        -o|--output) OUT=$2; shift ;;
        -q|--quiet)  QUIET=1 ;;
        *) printf 'build: unknown option: %s\n' "$1" >&2; exit 2 ;;
    esac
    shift
done
CC=${CC:-}
LD=${LD:-}
GNU_EFI=${GNU_EFI:-$HERE/gnu-efi}

find_eden_llvm_bin() {
    _build_dir="${EDEN_BUILD_DIR:-$HERE/../../../../build}"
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
    if command -v brew >/dev/null 2>&1; then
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

if [ -z "$CC" ] || [ -z "$LD" ]; then
    if ! command -v "${CC:-clang}" >/dev/null 2>&1 || ! command -v "${LD:-lld-link}" >/dev/null 2>&1; then
        _llvm_bin=$(find_eden_llvm_bin || find_brew_llvm_bin || true)
        if [ -n "$_llvm_bin" ]; then
            CC=${CC:-"$_llvm_bin/clang"}
            LD=${LD:-"$_llvm_bin/lld-link"}
        fi
    fi
fi
CC=${CC:-clang}
LD=${LD:-lld-link}
command -v "$CC" >/dev/null 2>&1 && command -v "$LD" >/dev/null 2>&1 ||
    { printf 'build: need clang and lld-link\n' >&2; exit 2; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$(dirname -- "$OUT")"

# no AVX/AVX2/FMA and no red zone: firmware state at handoff guarantees neither
FLAGS="-target x86_64-unknown-windows -ffreestanding -fno-stack-protector -fno-stack-check
 -fno-builtin -mno-red-zone -mno-avx -mno-avx2 -mno-fma -mno-stack-arg-probe -fshort-wchar -funsigned-char -O2
 -Wall -Wno-pointer-sign -Wno-unused-parameter
 -DEFI_FUNCTION_WRAPPER -DGNU_EFI_USE_MS_ABI -DCONFIG_x86_64 -DCONFIG_LOADER_x86_64
 -I$HERE/edenos/shim -I$HERE/include -I$HERE/edenos
 -I$GNU_EFI/inc -I$GNU_EFI/inc/x86_64 -I$GNU_EFI/inc/protocol"

# $1 source, $2 object, rest extra flags
compile() {
    _src=$1 _obj=$2
    shift 2
    # shellcheck disable=SC2086  # deliberate word splitting
    "$CC" $FLAGS "$@" -c -o "$TMP/$_obj" "$_src" || { printf 'build: %s failed\n' "$_src" >&2; exit 1; }
}

own=
for f in "$HERE"/src/*.c "$HERE"/src/jump.S "$HERE"/edenos/*.c; do
    o=$(basename "$f").obj
    compile "$f" "$o" -DXNU_LOADER_EDENOS -Werror=implicit-function-declaration
    own="$own $TMP/$o"
done
lib=
for f in "$GNU_EFI"/lib/*.c "$GNU_EFI"/lib/runtime/*.c "$GNU_EFI"/lib/x86_64/*.c; do
    o=efi_$(basename "$f" .c).obj
    # upstream's own warnings are not ours to fix
    compile "$f" "$o" -w -I"$GNU_EFI/lib"
    lib="$lib $TMP/$o"
done

# shellcheck disable=SC2086
"$LD" -machine:x64 -subsystem:efi_application -entry:efi_main -nodefaultlib -nxcompat:no \
    -timestamp:0 ${LDEXTRA:-} -out:"$OUT" $own -start-lib $lib -end-lib ||
    { printf 'build: link failed\n' >&2; exit 1; }
python3 -I "$HERE/../../image/pe.py" "$OUT" --require-subsystem 10 -q ||
    { printf 'build: %s is not a PE32+ EFI application\n' "$OUT" >&2; exit 1; }
[ "$QUIET" = 1 ] || printf 'build: wrote %s (%s bytes)\n' "$OUT" "$(wc -c < "$OUT" | tr -d ' ')"
