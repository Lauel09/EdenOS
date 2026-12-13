#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C40 host golden: build C40-probe against the host SDK and run it with
# Apple libxpc. The server must be a launchd LaunchAgent (MachServices) so
# its bootstrap check-in is owned by launchd; the client runs directly.
# Binary/plist live in $TMPDIR (launchd cannot exec from TCC-protected
# ~/Documents); logs stay in out/C40.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=${OUT:-"$ROOT/out/C40"}
NAME="com.eden.c40probe.$$"
W="${TMPDIR:-/tmp}/c40host.$$"
PROBE="$W/C40-probe-host"
PLIST="$W/$NAME.plist"
SRVLOG="$W/server.log"
DOMAIN="gui/$(id -u)"

mkdir -p "$OUT" "$W"
: > "$SRVLOG"
SDK=$(xcrun --sdk macosx --show-sdk-path)
xcrun --sdk macosx clang -fblocks -Wall -Wno-deprecated-declarations \
    -o "$PROBE" "$ROOT/tools/tests/C40-probe.c" \
    -L"$SDK/usr/lib/system" -lxpc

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
while ! grep -q 'C40 server-ready' "$SRVLOG" 2>/dev/null; do
    i=$((i + 1))
    [ "$i" -lt 100 ] || { echo "C40 host-run: server did not start"; cat "$SRVLOG"; exit 1; }
    sleep 0.1
done
if command -v timeout >/dev/null 2>&1; then
    timeout 120 "$PROBE" client "$NAME" > "$OUT/client.log" 2>&1 || true
else
    "$PROBE" client "$NAME" > "$OUT/client.log" 2>&1 || true
fi
cp "$SRVLOG" "$OUT/server.log"
cat "$OUT/client.log"
grep -q 'C40-END pass=[0-9]* fail=0' "$OUT/client.log" || {
    echo "C40 host-run: FAIL"; exit 1; }
cp "$OUT/client.log" "$ROOT/tools/tests/C40-probe.host.txt"
echo "C40 host-run: PASS"
