#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=${GATE_SYSROOT:-$BUILD/sysroot-arm64}
OUT=$ROOT/out/B6
IMPORTS=$ROOT/tools/tests/B6-libcurl-imports.txt
GITHTTPS=$(git --exec-path)/git-remote-https
mkdir -p "$OUT"

SEC=$SYSROOT/System/Library/Frameworks/Security.framework/Versions/A/Security
CF=$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
CS=$SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices
CSFW=$SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks

[ -f "$SEC" ] || { echo "closure: SKIP no Security in $SYSROOT"; exit 2; }
[ -f "$CF" ] || { echo "closure: SKIP no CoreFoundation in $SYSROOT"; exit 2; }

_exports() {
    dyld_info -exports "$1" 2>/dev/null | awk 'NF==2 && $1 ~ /^0x/ {print $2}' | sort -u
}
_exports "$SEC" > "$OUT/exports-Security.txt"
_exports "$CF" > "$OUT/exports-CoreFoundation.txt"
: > "$OUT/exports-CoreServices.txt"
if [ -f "$CS" ]; then
    _exports "$CS" >> "$OUT/exports-CoreServices.txt"
    otool -l "$CS" | awk '/LC_REEXPORT_DYLIB/{r=1} r&&/name /{print $2; r=0}' | while IFS= read -r lib; do
        [ -f "$SYSROOT$lib" ] && _exports "$SYSROOT$lib" >> "$OUT/exports-CoreServices.txt"
    done
fi
sort -u -o "$OUT/exports-CoreServices.txt" "$OUT/exports-CoreServices.txt"
if [ -f "$CSFW/CFNetwork.framework/Versions/A/CFNetwork" ]; then
    _exports "$CSFW/CFNetwork.framework/Versions/A/CFNetwork" > "$OUT/exports-CFNetwork.txt"
else
    : > "$OUT/exports-CFNetwork.txt"
fi

_rc=0
_n=0
while read -r lib sym; do
    _n=$((_n + 1))
    if ! grep -qx "$sym" "$OUT/exports-$lib.txt"; then
        printf 'closure.MISSING %s %s\n' "$lib" "$sym"
        _rc=1
    fi
done < "$IMPORTS"
printf 'closure.libcurl.checked=%d\n' "$_n"

for _bin in /usr/bin/curl "$GITHTTPS"; do
    [ -f "$_bin" ] || continue
    dyld_info -imports "$_bin" 2>/dev/null | grep -E '\(from (Security|CoreFoundation|CFNetwork|CoreServices)\)' | grep -v weak-import | sed -E 's/^[[:space:]]*([_A-Za-z0-9$]+).*\(from ([A-Za-z]+)\)/\2 \1/' | while read -r lib sym; do
        grep -qx "$sym" "$OUT/exports-$lib.txt" || printf 'closure.MISSING %s %s <- %s\n' "$lib" "$sym" "$_bin"
    done
    printf 'closure.%s.imports-from-umbrella=%s\n' "$(basename "$_bin")" "$(dyld_info -imports "$_bin" 2>/dev/null | grep -cE '\(from (Security|CoreFoundation|CFNetwork|CoreServices)\)' || true)"
done

if [ "$_rc" -eq 0 ]; then
    echo "closure: PASS"
else
    echo "closure: FAIL"
    exit 1
fi
