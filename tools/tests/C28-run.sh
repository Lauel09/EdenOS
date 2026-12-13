#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
if [ "$MODE" = host ]; then
  STAGE="$ROOT/out/C28/hoststage"
  WORK="$ROOT/out/C28/hostwork"
else
  STAGE=/usr/local/share/C28
  WORK=/tmp/c28work-run
fi
rm -rf "$WORK"; mkdir -p "$WORK"; cd "$WORK" || exit 2
export C28_LOG="$WORK/c28-init.log"
echo "== main =="; "$STAGE/C28probe" 2>&1; echo "rc=$? C28probe"; echo "FULLLOG=$(tr '\n' ',' < "$C28_LOG" 2>/dev/null)"
echo "== paths =="; "$STAGE/C28paths" 2>&1; echo "rc=$? C28paths"
echo "== classic =="; (cd "$WORK" && "$STAGE/C28classic" 2>&1); echo "rc=$? C28classic"
for v in 1015 11 12 13 14 15 26; do echo "== minos$v =="; "$STAGE/C28minos$v" "$v" 2>&1; echo "rc=$? minos$v"; done
echo "== adhoc =="; "$STAGE/C28adhoc" adhoc 2>&1; echo "rc=$? adhoc"
echo "== unsigned =="; "$STAGE/C28unsigned" unsigned 2>&1; echo "rc=$? unsigned"
echo "== modified =="; "$STAGE/C28modified" modified 2>&1; echo "rc=$? modified"
echo "C28-RUN-END"
