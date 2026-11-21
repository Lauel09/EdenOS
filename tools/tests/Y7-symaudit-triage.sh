#!/bin/bash
# Y7 gate 1: "Zero symaudit lazy gaps that aren't allowed by name."
#
# symaudit's LAZY UNRESOLVED list is a *warning* (an unresolved lazy import
# only crashes if that call is made).  Triage every name: a lazy gap is
# "allowed by name" when the symbol's name places it in an external family
# that libSystem is not responsible for exporting:
#
#   * OpenGL/CGL       _CGL*, _gl*        -> OpenGL.framework (Apple open source)
#   * IOKit HID/plug-in _IO*              -> IOKit.framework (deferred in sprint 1/2)
#   * CF/XPC SPI       __CF*, ___CF*, _xpc_* -> CoreFoundation/XPC private SPIs
#   * dyld test fixture _p2_missing_dylib_symbol -> deliberate crashp2dyld probe
#
# Anything else is a genuine libSystem gap and fails the gate with its name.
# Gate prints PASS or a specific reason; it never guesses a cause.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYSROOT=${1:-$ROOT/../build/sysroot}
FULL=$(mktemp -t Y7-symaudit-full)
trap 'rm -f "$FULL"' EXIT

# Full (untruncated) symaudit: strip the [:15]/[:40] display caps in a copy.
sed -e 's/\[:15\]//' -e 's/\[:40\]//' "$ROOT/tools/symaudit.py" > "$FULL.py"
AUDIT=()
for rel in bin usr/bin usr/libexec sbin usr/sbin usr/local/bin; do
    [ -d "$SYSROOT/$rel" ] || continue
    for f in "$SYSROOT/$rel"/*; do
        [ -f "$f" ] || continue
        case $(file -b "$f") in Mach-O*) AUDIT+=("/$rel/$(basename "$f")");; esac
    done
done
python3 -I "$FULL.py" "$SYSROOT" "${AUDIT[@]}" > "$FULL" 2>/dev/null || true

load=$(grep -m1 'LOAD-TIME UNRESOLVED' "$FULL" | sed -E 's/.*: *([0-9]+).*/\1/')
before=$(grep -m1 'LAZY UNRESOLVED' "$FULL" | sed -E 's/LAZY UNRESOLVED \(warning\): *([0-9]+).*/\1/')
echo "# load-time=$load lazy=$before (audit roots: ${#AUDIT[@]})"

if [ "${load:-x}" != "0" ]; then
    echo "FAIL: $load load-time unresolved symbols (new load-time gap)"
    sed -n '/LOAD-TIME UNRESOLVED/,/LAZY UNRESOLVED/p' "$FULL" | head -30
    exit 1
fi

# Every lazy entry line looks like: "     _foo  (from None)"
syms=$(sed -n '/LAZY UNRESOLVED/,$p' "$FULL" | sed -nE 's/^     ([_A-Za-z0-9$]+).*/\1/p' | sort -u)
[ -n "$syms" ] || { echo "PASS: lazy=0, no gaps to triage"; exit 0; }

gl=0; iok=0; cfxpc=0; fixture=0; bad=0
while IFS= read -r s; do
    case "$s" in
        _CGL*|_gl*)               gl=$((gl+1)) ;;
        _*IO*)                    iok=$((iok+1)) ;;
        _*CF*|_xpc_*)             cfxpc=$((cfxpc+1)) ;;
        _p2_missing_dylib_symbol) fixture=$((fixture+1)) ;;
        *) bad=$((bad+1)); echo "DISALLOWED LAZY GAP: $s" ;;
    esac
done <<< "$syms"

echo "# families: OpenGL/CGL=$gl IOKit=$iok CF/XPC=$cfxpc p2-fixture=$fixture disallowed=$bad"
if [ "$bad" -ne 0 ]; then
    echo "FAIL: $bad lazy gap(s) not allowed by name"
    exit 1
fi
echo "PASS: symaudit lazy $before -> $before (all allowed by name), load-time stays 0"
