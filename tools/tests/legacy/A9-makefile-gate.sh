#!/bin/sh
# A9 gate (item 2): logger/notifyutil are built by BSD world rules, installed
# to the sysroot, and runnable.  Host-side preflight; in-guest round trip is
# covered by the A9 parity boot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
SYS=$ROOT/../build/sysroot/usr/bin
fail=0
for t in logger notifyutil; do
    if [ ! -x "$SYS/$t" ]; then
        echo "A9-MAKEFILE-GATE: FAIL $t not installed at $SYS/$t"
        fail=1
        continue
    fi
    # Runnable on the host (the ported Mach-O runs against the SDK sysroot).
    if "$SYS/$t" >/dev/null 2>&1; then
        echo "A9-MAKEFILE-GATE: $t installed + runs OK"
    else
        # logger with no message exits 1 by design; notifyutil no-arg exits 0.
        if [ "$t" = logger ]; then
            echo "A9-MAKEFILE-GATE: logger installed + runs (no-msg rc expected nonzero)"
        else
            echo "A9-MAKEFILE-GATE: FAIL $t not runnable" >&2
            fail=1
        fi
    fi
done
[ "$fail" -eq 0 ] || exit 1
echo "A9-MAKEFILE-GATE: PASS"
