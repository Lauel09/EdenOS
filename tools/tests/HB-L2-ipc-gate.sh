#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L2-ipc-gate.sh — Cold-boot BULKTEST gate for cfprefsd, distnoted, lsd,
# CFPreferences/CFNotificationCenter/FSEvents cross-process IPC, and 6 libsystem_* re-exports.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BASE=$(CDPATH= cd -- "$ROOT/.." && pwd)
OUT="$BASE/out/HB-L2-ipc"
SDK="$BASE/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SYSROOT="$BASE/build/sysroot-arm64"
mkdir -p "$OUT/stage"

# 1. Verify all 6 libsystem_* umbrella re-exports in libSystem.B.dylib
for sub in oslog sysctl telemetry trust util voucher; do
	if ! otool -L "$SYSROOT/usr/lib/libSystem.B.dylib" | grep -q "libsystem_${sub}.dylib"; then
		echo "FAIL: libSystem.B.dylib missing re-export for libsystem_${sub}.dylib" >&2
		exit 1
	fi
done

# 2. Verify stale org.ravyn.d16ws-app.plist is removed from sysroot
if [ -e "$SYSROOT/System/Library/LaunchDaemons/org.ravyn.d16ws-app.plist" ]; then
	echo "FAIL: stale org.ravyn.d16ws-app.plist still in sysroot" >&2
	exit 1
fi

# 3. Compile 2-process IPC probe for arm64
xcrun clang -arch arm64 -O2 -Wall -Wextra -Werror \
	--sysroot="$SDK" -mmacos-version-min=11.0 \
	-I"$ROOT/Frameworks" \
	-F"$SYSROOT/System/Library/Frameworks" \
	-F"$SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
	-L"$SYSROOT/usr/lib" -L"$SYSROOT/usr/lib/system" \
	"$HERE/HB-L2-ipc-probe.c" \
	-o "$OUT/stage/HB-L2-ipc-probe" \
	-framework CoreFoundation -framework CoreServices -framework FSEvents -lSystem

# 4. Guest wrapper: verify daemons live under launchd, then run 2-process probe
cat > "$OUT/stage/HB-L2-ipc-guest.sh" << 'EOF'
#!/bin/sh
set -eu
for d in cfprefsd distnoted lsd; do
	i=0
	while [ $i -lt 40 ]; do
		if ps auxww 2>/dev/null | grep -v grep | grep -q "/usr/libexec/$d"; then
			break
		fi
		sleep 0.2
		i=$((i + 1))
	done
	if ! ps auxww 2>/dev/null | grep -v grep | grep -q "/usr/libexec/$d"; then
		echo "FAIL: daemon $d not live under launchd" >&2
		ps auxww >&2 || true
		exit 1
	fi
	echo "LIVE: /usr/libexec/$d"
done
exec /usr/local/bin/HB-L2-ipc-probe
EOF
chmod +x "$OUT/stage/HB-L2-ipc-guest.sh"

sha() { shasum -a 256 "$1" | awk '{print $1}'; }

# 5. Stage cold-boot BULKTEST request (warm: no)
REQ="$BASE/fleet/test-requests/HB-L2-ipc.md"
cat > "$REQ" << EOF
# HB-L2-ipc: CoreServices IPC daemons + CFPreferences/distnoted/FSEvents + libSystem re-exports

\`\`\`req
ready: yes
mode: serial
warm: no
timeout_s: 600
artifacts:
  usr/lib/libSystem.B.dylib $(sha "$SYSROOT/usr/lib/libSystem.B.dylib")
  usr/lib/system/libsystem_notify.dylib $(sha "$SYSROOT/usr/lib/system/libsystem_notify.dylib")
  usr/lib/system/libsystem_oslog.dylib $(sha "$SYSROOT/usr/lib/system/libsystem_oslog.dylib")
  usr/lib/system/libsystem_sysctl.dylib $(sha "$SYSROOT/usr/lib/system/libsystem_sysctl.dylib")
  usr/lib/system/libsystem_telemetry.dylib $(sha "$SYSROOT/usr/lib/system/libsystem_telemetry.dylib")
  usr/lib/system/libsystem_trust.dylib $(sha "$SYSROOT/usr/lib/system/libsystem_trust.dylib")
  usr/lib/system/libsystem_util.dylib $(sha "$SYSROOT/usr/lib/system/libsystem_util.dylib")
  usr/lib/system/libsystem_voucher.dylib $(sha "$SYSROOT/usr/lib/system/libsystem_voucher.dylib")
  System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation $(sha "$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation")
  usr/libexec/cfprefsd $(sha "$SYSROOT/usr/libexec/cfprefsd")
  usr/libexec/distnoted $(sha "$SYSROOT/usr/libexec/distnoted")
  usr/libexec/lsd $(sha "$SYSROOT/usr/libexec/lsd")
  System/Library/LaunchDaemons/com.apple.cfprefsd.xpc.daemon.plist $(sha "$SYSROOT/System/Library/LaunchDaemons/com.apple.cfprefsd.xpc.daemon.plist")
  System/Library/LaunchDaemons/com.apple.distnoted.xpc.daemon.plist $(sha "$SYSROOT/System/Library/LaunchDaemons/com.apple.distnoted.xpc.daemon.plist")
  System/Library/LaunchDaemons/com.apple.lsd.plist $(sha "$SYSROOT/System/Library/LaunchDaemons/com.apple.lsd.plist")
  System/Library/LaunchDaemons/com.apple.notifyd.plist $(sha "$SYSROOT/System/Library/LaunchDaemons/com.apple.notifyd.plist")
  usr/local/bin/HB-L2-ipc-probe $(sha "$OUT/stage/HB-L2-ipc-probe") $OUT/stage/HB-L2-ipc-probe
  usr/local/bin/HB-L2-ipc-guest.sh $(sha "$OUT/stage/HB-L2-ipc-guest.sh") $OUT/stage/HB-L2-ipc-guest.sh
probes:
  /usr/local/bin/HB-L2-ipc-guest.sh => HB-L2-IPC-GATE ALL-PASS
\`\`\`
EOF

echo "HB-L2-IPC-GATE STAGED req=$REQ"
if [ "${1:-}" = "--run" ]; then
	"$ROOT/tools/tests/req-run.sh" HB-L2-ipc --force
	SERIAL="$ROOT/out/arm64-bulktest/req-HB-L2-ipc/serial.log"
	if [ -f "$SERIAL" ] && grep -Eq "pid=[12] libsystem_notify::notifyd_unreachable" "$SERIAL"; then
		echo "FAIL: PID 1/2 notifyd_unreachable still present in serial.log" >&2
		exit 1
	fi
	echo "PASS: zero PID 1/2 notifyd_unreachable in cold-boot serial.log"
elif [ "${1:-}" = "--dry" ]; then
	exec "$ROOT/tools/tests/req-run.sh" HB-L2-ipc --dry --force
fi
