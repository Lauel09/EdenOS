#!/bin/bash
# W5 helper: run tools/symaudit.py over the staged userland of a sysroot,
# using the same audit-root set as tools/xnu-boot.sh.  Prints the full report
# and a one-line summary.  Usage: w5-symaudit.sh [SYSROOT]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYSROOT=${1:-$ROOT/../build/sysroot}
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
python3 -I "$ROOT/tools/symaudit.py" "$SYSROOT" "${AUDIT[@]}"
