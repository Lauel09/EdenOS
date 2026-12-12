#!/bin/sh
# B7 export parity: libcurl.4.dylib exports vs the macOS SDK libcurl.4.tbd.
# Host-only static check (no boot).  Usage: B7-exports.sh [dylib [tbd]]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
SYSROOT=${GATE_SYSROOT:-$ROOT/../build/sysroot-arm64}
LIB=${1:-$SYSROOT/usr/lib/libcurl.4.dylib}
TBD=${2:-$(xcrun --show-sdk-path 2>/dev/null)/usr/lib/libcurl.4.tbd}
OUT=$ROOT/out/B7
mkdir -p "$OUT"

[ -f "$LIB" ] || { echo "B7-exports: SKIP no libcurl at $LIB" >&2; exit 2; }
[ -f "$TBD" ] || { echo "B7-exports: SKIP no SDK tbd at $TBD" >&2; exit 2; }

grep -o '_curl_[A-Za-z0-9_]*' "$TBD" | sort -u > "$OUT/tbd.syms"
dyld_info -exports "$LIB" 2>/dev/null | awk '$1 ~ /^0x/ && NF==2 {print $2}' | sort -u > "$OUT/lib.syms"
_n=$(wc -l < "$OUT/tbd.syms" | tr -d ' ')
_m=$(comm -23 "$OUT/tbd.syms" "$OUT/lib.syms")
_e=$(comm -13 "$OUT/tbd.syms" "$OUT/lib.syms")
[ -z "$_m" ] || { echo "MISSING:"; echo "$_m"; }
[ -z "$_e" ] || { echo "EXTRA:"; echo "$_e"; }
if [ -z "$_m" ] && [ -z "$_e" ]; then
    echo "B7-exports: PASS ($_n/$_n symbols)"
else
    echo "B7-exports: FAIL"
    exit 1
fi
