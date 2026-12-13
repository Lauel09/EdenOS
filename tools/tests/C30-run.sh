#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
if [ "$MODE" = host ]; then
  BIN="$ROOT/out/C30/host/C30-rtprobe"
else
  BIN=/usr/local/bin/C30-rtprobe
fi
echo "C30-BEGIN"
TMP=/tmp/c30_probe.out
"$BIN" > "$TMP" 2>&1
RC=$?
cat "$TMP"
echo "C30-RUN rc=$RC"
exit $RC
