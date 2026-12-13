#!/bin/sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
SYS=${1:-$ROOT/../build/sysroot}
HEADCT=$(git -C "$ROOT" show -s --format=%ct HEAD 2>/dev/null || echo 0)
fail=0
check() {
    p="$SYS/$1"
    if [ ! -f "$p" ]; then echo "MISSING $1"; fail=1; return; fi
    a=$(file -b "$p" | grep -o 'x86_64' | head -1)
    mt=$(stat -f %m "$p")
    sz=$(stat -f %z "$p")
    st=FRESH
    [ "$mt" -lt "$HEADCT" ] && st=STALE
    [ -n "$a" ] || { echo "BADARCH $1 $(file -b "$p" | cut -c1-60)"; fail=1; }
    [ "$st" = FRESH ] || fail=1
    printf '%s %s size=%s mtime=%s sha=%s\n' "$st" "$1" "$sz" "$mt" "$(shasum -a 256 "$p" | cut -c1-16)"
}
check System/Library/Kernels/kernel
check usr/lib/system/libsystem_c.dylib
check usr/lib/system/libsystem_kernel.dylib
check usr/lib/libSystem.B.dylib
check usr/lib/system/libdispatch.dylib
check usr/lib/dyld
check System/Library/Frameworks/CoreFoundation.framework/CoreFoundation
check bin/zsh
if ! "$ROOT/tools/compat/kxld-symcheck" --sysroot "$SYS" --arch x86_64; then
    echo "KXLD-SYMCHECK FAIL"
    fail=1
fi
[ "$fail" = 0 ] && echo "X15-PROBE PASS headct=$HEADCT" || echo "X15-PROBE FAIL headct=$HEADCT"
exit "$fail"
