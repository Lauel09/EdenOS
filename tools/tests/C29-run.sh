#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
if [ "$MODE" = host ]; then
  BIN="$ROOT/out/C29/host/C29probe"
  WORK="$ROOT/out/C29/host/work"
else
  BIN=/usr/local/share/C29/C29probe
  WORK=/tmp/c29work-run
fi
rm -rf "$WORK"; mkdir -p "$WORK"; cd "$WORK" || exit 2
echo "C29-BEGIN"
if [ "$MODE" = host ]; then
  "$BIN" > /tmp/C29.out 2>&1
else
  "$BIN" > /tmp/C29.out
fi
RC=$?
cat /tmp/C29.out
echo "C29-RUN rc=$RC"
exit $RC
