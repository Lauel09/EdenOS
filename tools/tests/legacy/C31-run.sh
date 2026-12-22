#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C31 probe runner: host mode runs the local build, guest mode runs the
# installed probe against the staged golden.  tools/tests/C31-run.sh [host|guest]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
if [ "$MODE" = host ]; then
    BIN="$ROOT/out/C31/host/C31probe"
    GOLD="$ROOT/tools/tests/C31-probe.host.txt"
else
    BIN=/usr/local/bin/C31probe
    GOLD=/usr/local/share/C31/C31-probe.host.txt
fi
echo "C31-BEGIN mode=$MODE"
"$BIN" --check "$GOLD"
RC=$?
echo "C31-END rc=$RC"
exit $RC
