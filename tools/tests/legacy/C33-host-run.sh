#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C33 host golden: build C33-xproc against the host SDK and run the
# Apple-libxpc two-process differential under a launchd LaunchAgent.
# Binary/plist live in $TMPDIR (launchd cannot exec from TCC-protected
# ~/Documents); the serial log stays in out/C33.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=${OUT:-"$ROOT/out/C33"}
NAME="com.eden.c33probe.$$"
W="${TMPDIR:-/tmp}/c33host.$$"
PROBE="$W/C33-xproc-host"
PLIST="$W/$NAME.plist"
SRVLOG="$W/server.log"
DOMAIN="gui/$(id -u)"

mkdir -p "$OUT" "$W"
: > "$SRVLOG"
SDK=$(xcrun --sdk macosx --show-sdk-path)
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations \
    -o "$PROBE" "$ROOT/tools/tests/C33-xproc.c" -L"$SDK/usr/lib/system" -lxpc

cleanup() {
    launchctl bootout "$DOMAIN/$NAME" 2>/dev/null || true
    rm -rf "$W"
}
trap cleanup EXIT INT TERM

launchctl bootout "$DOMAIN/$NAME" 2>/dev/null || true
cat > "$PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key><string>$NAME</string>
    <key>ProgramArguments</key>
    <array><string>$PROBE</string><string>server</string><string>$NAME</string></array>
    <key>MachServices</key><dict><key>$NAME</key><true/></dict>
    <key>RunAtLoad</key><true/>
    <key>StandardOutPath</key><string>$SRVLOG</string>
    <key>StandardErrorPath</key><string>$SRVLOG</string>
</dict>
</plist>
EOF
launchctl bootstrap "$DOMAIN" "$PLIST"
i=0
while ! grep -q 'C33 server-ready' "$SRVLOG" 2>/dev/null; do
    i=$((i + 1))
    [ "$i" -lt 100 ] || { echo "C33 host-run: server did not start"; cat "$SRVLOG"; exit 1; }
    sleep 0.1
done
if command -v timeout >/dev/null 2>&1; then
    timeout 60 "$PROBE" client "$NAME" || true
else
    "$PROBE" client "$NAME" || true
fi
cp "$SRVLOG" "$OUT/server.log"
