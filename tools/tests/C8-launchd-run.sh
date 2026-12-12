#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
LABEL=com.eden.c8.launchd
SERVICE=com.eden.c8.launchd.svc
LC=/bin/launchctl

if [ "$MODE" = guest ]; then
	OUT=/tmp/C8LD
	BIN=/usr/local/bin/C8-launchd
	PLISTDIR=/Library/LaunchDaemons
else
	OUT=${TMPDIR:-/tmp}/C8LD
	BIN=$OUT/C8-launchd
	PLISTDIR=$OUT
fi
mkdir -p "$OUT" "$PLISTDIR" || exit 2
PLIST=$PLISTDIR/$LABEL.plist
SERVERLOG=$OUT/server.log

if [ "$MODE" != guest ]; then
	BUILT=$ROOT/out/C8/C8-launchd
	mkdir -p "$ROOT/out/C8"
	clang -O2 -std=gnu17 -Wall -mmacosx-version-min=10.15 -o "$BUILT" "$HERE/C8-launchd.c" || exit 2
	cp "$BUILT" "$BIN"
fi

sed -e "s|@LABEL@|$LABEL|" -e "s|@BIN@|$BIN|" -e "s|@SERVICE@|$SERVICE|" \
	-e "s|@OUT@|$SERVERLOG|" "$HERE/C8-launchd.plist.in" > "$PLIST" || exit 2
rm -f "$SERVERLOG"

if [ "$MODE" = guest ]; then
	"$LC" unload "$PLIST" >/dev/null 2>&1
	"$LC" load -w "$PLIST"
	echo "C8LDR-LOAD=$?"
else
	MYUID=$(id -u)
	"$LC" bootout "gui/$MYUID/$LABEL" >/dev/null 2>&1
	"$LC" bootstrap "gui/$MYUID" "$PLIST"
	echo "C8LDR-BOOTSTRAP=$?"
fi

if [ -e "$SERVERLOG" ]; then echo "C8LDR-BEFORE=present"; else echo "C8LDR-BEFORE=absent"; fi

"$BIN" client "$SERVICE"
echo "C8LDR-CLIENT-RC=$?"

i=0
while [ ! -s "$SERVERLOG" ] && [ "$i" -lt 10 ]; do
	sleep 1
	i=$((i+1))
done

if [ -s "$SERVERLOG" ]; then
	echo "C8LDR-SERVERLOG"
	cat "$SERVERLOG"
else
	echo "C8LDR-SERVERLOG=missing"
fi

if [ "$MODE" = guest ]; then
	"$LC" unload "$PLIST"
	echo "C8LDR-UNLOAD=$?"
else
	"$LC" bootout "gui/$(id -u)/$LABEL"
	echo "C8LDR-BOOTOUT=$?"
fi
