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
EXTRA=""
if [ -n "${E7_SYSROOT:-}" ]; then
    EXTRA="--sysroot=$E7_SYSROOT -mmacos-version-min=10.15"
fi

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
$KXT/algorithms/e7_utils.c $KXT/algorithms/e7_digests.c $KXT/algorithms/e7_aes.c"

OBJS=""
for s in $SRCS; do
    o="$INC/$(basename "$s").o"
    case "$s" in
        *.cc|*.cpp) $CXX $EXTRA -c -w -I "$INC" -I "$KXT" "$s" -o "$o" ;;
        *)          $CC $EXTRA -c -w -I "$INC" -I "$KXT" "$s" -o "$o" ;;
    esac
    OBJS="$OBJS $o"
done
# shellcheck disable=SC2086
$CXX $EXTRA $OBJS -o "$OUT"
