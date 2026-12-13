#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
if [ "$MODE" = host ]; then
  BIN="$ROOT/out/C25/host/C25probe"
  WORK="$ROOT/out/C25/host/work"
else
  BIN=/usr/local/share/C25/C25probe
  WORK=/tmp/c25work-run
fi
rm -rf "$WORK"; mkdir -p "$WORK"; cd "$WORK" || exit 2
"$BIN"
RC=$?
echo "C25-RUN rc=$RC"
exit $RC
