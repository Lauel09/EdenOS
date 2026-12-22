#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
WANT=${2:-all}
if [ "$MODE" = host ]; then
	ASSET=$ROOT/out/C21/bin
	OTOOL=$ASSET/otool
else
	ASSET=/usr/local/share/C21
	OTOOL=$ASSET/otool
fi

echo "C21-PROBE mode=$MODE check=$WANT"
FAIL=0

if [ "$WANT" = all ] || [ "$WANT" = execstress ]; then
	echo "C21-BEGIN execstress"
	"$ASSET/C21stress" 200 10 "$ASSET/C21cxx" "$ASSET/C21dl" "$OTOOL"
	RC=$?
	echo "C21-END execstress rc=$RC"
	[ "$RC" -ne 0 ] && FAIL=1
fi

if [ "$WANT" = all ] || [ "$WANT" = pagein ]; then
	echo "C21-BEGIN pagein"
	"$ASSET/C21pagein" 40 "$ASSET/C21stress"
	RC=$?
	echo "C21-END pagein rc=$RC"
	[ "$RC" -ne 0 ] && FAIL=1
fi

if [ "$FAIL" -eq 0 ]; then
	echo "C21-RESULT: PASS"
else
	echo "C21-RESULT: FAIL"
fi
exit $FAIL
