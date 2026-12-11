#!/bin/bash
# W5 helper: run tools/symaudit.py over the staged userland of a sysroot,
# using the same audit-root set as tools/xnu-boot.sh.  Prints the full report
# and a one-line summary.  Usage: w5-symaudit.sh [SYSROOT]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYSROOT=${1:-}
if [ -z "$SYSROOT" ]; then
    # arm64 is the default architecture now: prefer the arm64 sysroot when
    # it exists; the x86_64 sysroot remains the fallback.  An explicit
    # argument still wins.
    if [ -d "$ROOT/../build/sysroot-arm64" ]; then SYSROOT=$ROOT/../build/sysroot-arm64
    else SYSROOT=$ROOT/../build/sysroot; fi
fi
AUDIT=()
for rel in bin usr/bin usr/libexec sbin usr/sbin usr/local/bin; do
    [ -d "$SYSROOT/$rel" ] || continue
    for f in "$SYSROOT/$rel"/*; do
        [ -f "$f" ] || continue
        case $(file -b "$f") in
            Mach-O*) AUDIT+=("/$rel/$(basename "$f")") ;;
        esac
    done
done
echo "# audit roots: ${#AUDIT[@]}" >&2
if [ "${#AUDIT[@]}" -eq 0 ]; then
    # macOS bash 3.2 treats an empty "${AUDIT[@]}" under `set -u` as an
    # unbound variable; an empty userland (sysroot-arm64 pre-userland) has
    # nothing to audit, which is a result, not a crash.
    echo "# symaudit: no Mach-O userland binaries under $SYSROOT (bin usr/bin usr/libexec sbin usr/sbin usr/local/bin); nothing to audit" >&2
    exit 0
fi
python3 -I "$ROOT/tools/symaudit.py" "$SYSROOT" "${AUDIT[@]}"
