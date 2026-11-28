#!/bin/sh
# E7 step 1: origin inventory of Kernel/Extensions/corecrypto.
# Class (a) = byte-identical to Apple's xnu copy (APSL, published with xnu),
# class (b) = clear APSL grant (yarrow/, kext/), class (u) = unknown origin.
# We use ONLY cmp (byte identity), wc (line counts) and nm (exported symbols
# of built objects), never the contents of the source files we are replacing.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
KXT=$ROOT/Kernel/Extensions/corecrypto
XNU=$ROOT/Kernel/xnu/EXTERNAL_HEADERS/corecrypto
OBJ=${1:-$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Kernel/Extensions/corecrypto}

echo "# E7 corecrypto source inventory"
echo
echo "## Headers: include/corecrypto vs xnu copy"
printf '%-14s %-24s %s\n' CLASS HEADER LINES
for f in "$KXT"/include/corecrypto/*.h; do
    b=${f##*/}
    if [ -f "$XNU/$b" ]; then
        if cmp -s "$f" "$XNU/$b"; then c=a; else c=u; fi
    else
        c=u
    fi
    printf '%-14s %-24s %s\n' "$c" "$b" "$(wc -l < "$f" | tr -d ' ')"
done | sort -k2

echo
echo "## Implementation files: origin and exported symbols (nm on built objects)"
printf '%-14s %-34s %-6s %s\n' CLASS FILE LINES SYMBOLS
for f in "$KXT"/*.c "$KXT"/*.h "$KXT"/algorithms/*.c "$KXT"/algorithms/*.cc \
        "$KXT"/algorithms/*.cpp "$KXT"/algorithms/*.h "$KXT"/algorithms/yarrow/* \
        "$KXT"/kext/* "$KXT"/user/*; do
    [ -f "$f" ] || continue
    rel=${f#$KXT/}
    case "$rel" in
        algorithms/yarrow/*|kext/*) c=b ;;
        cc_abort.h|user/*|algorithms/e7_*) c=c ;;
        *) c=u ;;
    esac
    n=${rel%.c}; n=${n%.cc}; n=${n%.cpp}
    o="$OBJ/$n.o"
    syms=""
    if [ -f "$o" ]; then
        syms=$(nm -gU "$o" 2>/dev/null | awk '$2 != "U" {print $3}' \
               | grep -v '^_kmod_info$\|^___stack_chk' | sort -u | tr '\n' ' ')
    fi
    printf '%-14s %-34s %-6s %s\n' "$c" "$rel" "$(wc -l < "$f" | tr -d ' ')" "$syms"
done | sort -k2
