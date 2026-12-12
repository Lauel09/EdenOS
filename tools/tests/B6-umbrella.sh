#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=${GATE_SYSROOT:-$BUILD/sysroot-arm64}
HOSTSDK=$(xcrun --show-sdk-path)
TBD=$HOSTSDK/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices.tbd
CS=$SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices
OUT=$ROOT/out/B6
mkdir -p "$OUT"

[ -f "$TBD" ] || { echo "umbrella: SKIP no host CoreServices.tbd"; exit 2; }
[ -f "$CS" ] || { echo "umbrella: SKIP no CoreServices in $SYSROOT"; exit 2; }

awk '/^---/{n++; next} n==1&&/^reexported-libraries:/{r=1; next} r&&/libraries:/{l=1} l{print; if ($0 ~ /\]/) exit}' "$TBD" \
    | grep -o "'/System/Library/Frameworks/[^']*'" | tr -d "'" | sort > "$OUT/umbrella-tbd.txt"
otool -l "$CS" | awk '/LC_REEXPORT_DYLIB/{r=1} r&&/name /{print $2; r=0}' | sort > "$OUT/umbrella-actual.txt"

printf 'umbrella.tbd=%s\n' "$(wc -l < "$OUT/umbrella-tbd.txt" | tr -d ' ')"
printf 'umbrella.actual=%s\n' "$(wc -l < "$OUT/umbrella-actual.txt" | tr -d ' ')"
_missing=$(comm -23 "$OUT/umbrella-tbd.txt" "$OUT/umbrella-actual.txt")
_extra=$(comm -13 "$OUT/umbrella-tbd.txt" "$OUT/umbrella-actual.txt")
[ -z "$_missing" ] || printf 'umbrella.missing=%s\n' "$(echo "$_missing" | tr '\n' ' ')"
[ -z "$_extra" ] || printf 'umbrella.extra=%s\n' "$(echo "$_extra" | tr '\n' ' ')"
_res=0
while IFS= read -r lib; do
    [ -f "$SYSROOT$lib" ] || { printf 'umbrella.unresolved=%s\n' "$lib"; _res=$((_res + 1)); }
done < "$OUT/umbrella-actual.txt"
printf 'umbrella.unresolved.count=%d\n' "$_res"
if [ -z "$_missing" ] && [ -z "$_extra" ] && [ "$_res" -eq 0 ]; then
    echo "umbrella: PASS"
else
    echo "umbrella: FAIL"
    exit 1
fi
