#!/bin/bash
# Build the E7 KAT/fuzz harness.  Usage:
#   E7-kat-build.sh host OUT          # host CommonCrypto golden generator
#   E7-kat-build.sh kpi OUT [CXX CC]  # corecrypto KPI path (host or cross toolchain)
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
KXT=$ROOT/Kernel/Extensions/corecrypto
MODE=${1:?host|kpi}
OUT=${2:?output path}
CC=${3:-clang}
CXX=${4:-clang++}

if [ "$MODE" = host ]; then
    "$CC" -w -DE7_HOST "$HERE/E7-kat.c" -o "$OUT"
    exit 0
fi

# The KPI path needs <corecrypto/cc_abort.h> at the kext root: stage a private
# include tree so no build products are left in the source directory.
INC=$(mktemp -d)
trap 'rm -rf "$INC"' EXIT
mkdir -p "$INC/corecrypto"
cp "$KXT"/include/corecrypto/*.h "$INC/corecrypto/"
cp "$KXT"/cc_abort.h "$INC/corecrypto/"

# Only the clean-room algorithm files are linked; yarrow and the kext glue are
# not part of the digest/AES KPI path exercised here.
SRCS="$HERE/E7-kat.c
$KXT/cc_clear.c $KXT/cc_cmp_safe.c $KXT/cc_debug.c $KXT/cc_digest.c
$KXT/algorithms/aes_cbc.c $KXT/algorithms/aes_ecb.c $KXT/algorithms/aes128.c
$KXT/algorithms/md5.c $KXT/algorithms/md5_impl.cpp
$KXT/algorithms/sha1.c $KXT/algorithms/sha1_impl.cc
$KXT/algorithms/sha256.cc $KXT/algorithms/sha512.cc
$KXT/algorithms/pdcrypto_digest_final.c $KXT/algorithms/pdcrypto_digest_init.c
$KXT/algorithms/pdcrypto_digest_update.c"

OBJS=""
for s in $SRCS; do
    o="$INC/$(basename "$s").o"
    case "$s" in
        *.cc|*.cpp) "$CXX" -c -w -I "$INC" -I "$KXT" "$s" -o "$o" ;;
        *)          "$CC"  -c -w -I "$INC" -I "$KXT" "$s" -o "$o" ;;
    esac
    OBJS="$OBJS $o"
done
# shellcheck disable=SC2086
"$CXX" $OBJS -o "$OUT"
