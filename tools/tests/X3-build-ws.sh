#!/bin/sh
# X3: rebuild the input lane's userland pieces into the private build and
# stage WindowServer at the app-bundle path the launchd test job actually runs.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
SYSROOT=$BUILD/sysroot
APP=$SYSROOT/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer

sh "$ROOT/tools/tests/X3-build-epoll.sh"
sh "$ROOT/tools/tests/X3-build-libinput.sh"
sh "$ROOT/tools/tests/w1-build-ws.sh"
cp -f "$SYSROOT/usr/local/bin/WindowServer" "$APP"
echo "X3: staged $APP"
