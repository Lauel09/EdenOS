#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L6-wifi-gate.sh: Build & promote IO80211Family.kext + kernelcache +
# airportd + CoreWLAN.framework under ../coord/buildlock and prove on cold BULKTEST.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
FLEET=$(CDPATH= cd -- "$ROOT/../fleet" && pwd -P)
SYSROOT="$BUILD/sysroot-arm64"
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT="$ROOT/../out/HB-L6-wifi"
STAGE="$OUT/stage"
RUN_MODE="${1:---run}"

mkdir -p "$OUT" "$STAGE" "$COORD"

LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$LOCK"
            continue
        fi
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L6-wifi %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$LOCK"; LOCKED=0; }
trap lock_release EXIT INT TERM

sha() { shasum -a 256 "$1" | awk '{print $1}'; }

lock_acquire

echo "HB-L6-wifi: 1/5 building IO80211Family.kext (arm64)"
KDIR="$ROOT/Kernel/Extensions/IO80211Family"
find "$KDIR" \( -name '*.o' -o -name '.depend*' \) -type f -delete
rm -rf "$KDIR/kmod_info.c" "$KDIR/IO80211Family.kext"
mkdir -p "$KDIR/IO80211Family.kext/Contents/MacOS"
env ROOT_SOURCE_DIR="$ROOT" SRCROOT="$ROOT" SRCTOP="$ROOT" ROOT_BINARY_DIR="$BUILD" \
    RAVYN_SDKROOT="$SDK" SYSROOT_DIR="$SYSROOT" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" \
    CC="$TC/usr/bin/clang" CXX="$TC/usr/bin/clang++" AR="$TC/usr/bin/ar" NM="$TC/usr/bin/nm" LD="$TC/usr/bin/ld64" \
    MIGCOM="$TC/usr/libexec/migcom" MIG="$TC/usr/bin/mig" IIG="$TC/usr/bin/iig" UNIFDEF="$TC/usr/bin/unifdef" \
    MACOS_VERSION_MIN=10.15 KERNEL_CONFIGS=RELEASE ARCH_CONFIGS=ARM64 TARGET_ARCH=arm64 \
    MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj" \
    bmake -m "$ROOT/BSD/share/mk" -j2 -C "$KDIR" all > "$OUT/kext-build.log" 2>&1
rm -rf "$SYSROOT/System/Library/Extensions/IO80211Family.kext"
cp -Rf "$KDIR/IO80211Family.kext" "$SYSROOT/System/Library/Extensions/"
find "$KDIR" \( -name '*.o' -o -name '.depend*' \) -type f -delete
rm -rf "$KDIR/kmod_info.c" "$KDIR/IO80211Family.kext"

echo "HB-L6-wifi: 2/5 regenerating arm64 kernelcache"
sh "$ROOT/tools/tests/B1-kc.sh" "$SYSROOT" > "$OUT/kc-build.log" 2>&1
grep -q "com.apple.iokit.IO80211Family" "$SYSROOT/System/Library/Kernels/kernelcache.manifest.json" || {
    echo "FAIL: IO80211Family not in kernelcache manifest" >&2; exit 1; }

echo "HB-L6-wifi: 3/5 building airportd + LaunchDaemon plist"
CC="$TC/usr/bin/clang"
LD_FLAG="--ld-path=$TC/usr/bin/ld64"
COMMON="--target=aarch64-apple-darwin --sysroot=$SDK -mmacos-version-min=11.0 -O2"
"$CC" $COMMON -std=c11 -Wall -Wextra -Werror "$LD_FLAG" \
    -I"$ROOT/CoreServices/airportd" -I"$ROOT/Kernel/Extensions/IO80211Family" \
    -o "$STAGE/airportd" \
    "$ROOT/CoreServices/airportd/main.c" "$ROOT/CoreServices/airportd/wpa_crypto.c" \
    -lSystem -lpthread
install -m 755 "$STAGE/airportd" "$SYSROOT/usr/libexec/airportd"
install -m 644 "$ROOT/SystemLibrary/LaunchDaemons/com.apple.airportd.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/com.apple.airportd.plist"

echo "HB-L6-wifi: 4/5 building CoreWLAN.framework"
FW_STAGE="$STAGE/CoreWLAN.framework"
rm -rf "$FW_STAGE"
mkdir -p "$FW_STAGE/Versions/A/Headers" "$FW_STAGE/Versions/A/Modules" "$FW_STAGE/Versions/A/Resources"
cp -f "$ROOT/Frameworks/CoreWLAN/"*.h "$FW_STAGE/Versions/A/Headers/"
cp -f "$ROOT/Frameworks/CoreWLAN/module.modulemap" "$FW_STAGE/Versions/A/Modules/module.modulemap"
cp -f "$ROOT/Frameworks/CoreWLAN/Info.plist" "$FW_STAGE/Versions/A/Resources/Info.plist"
ln -sfn A "$FW_STAGE/Versions/Current"
ln -sfn Versions/Current/CoreWLAN "$FW_STAGE/CoreWLAN"
ln -sfn Versions/Current/Headers "$FW_STAGE/Headers"
ln -sfn Versions/Current/Modules "$FW_STAGE/Modules"
ln -sfn Versions/Current/Resources "$FW_STAGE/Resources"
"$CC" $COMMON -dynamiclib -fobjc-arc -fblocks -Wall -Wextra -Wno-nullability-completeness "$LD_FLAG" \
    -install_name /System/Library/Frameworks/CoreWLAN.framework/Versions/A/CoreWLAN \
    -Wl,-current_version,1657.0.0 -Wl,-compatibility_version,1.0.0 \
    -F"$STAGE" -I"$ROOT/CoreServices/airportd" -I"$ROOT/Kernel/Extensions/IO80211Family" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$FW_STAGE/Versions/A/CoreWLAN" \
    "$ROOT/Frameworks/CoreWLAN/CoreWLAN.m" \
    -framework Foundation -lobjc -lSystem
for _d in "$SDK/System/Library/Frameworks" "$SYSROOT/System/Library/Frameworks"; do
    rm -rf "$_d/CoreWLAN.framework"
    cp -Rf "$FW_STAGE" "$_d/"
done

echo "HB-L6-wifi: 5/5 building unmodified CoreWLAN Objective-C probe"
"$CC" $COMMON -fobjc-arc -Wall -Wextra -Wno-nullability-completeness "$LD_FLAG" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$STAGE/HB-L6-wifi-probe" \
    "$ROOT/tools/tests/HB-L6-wifi-probe.m" \
    -framework CoreWLAN -framework Foundation -lobjc -lSystem
install -m 755 "$STAGE/HB-L6-wifi-probe" "$SYSROOT/usr/local/bin/HB-L6-wifi-probe"

cat > "$STAGE/HB-L6-wifi-guest.sh" << 'EOF'
#!/bin/sh
set -u
# Wait for airportd socket under launchd
i=0
while [ $i -lt 50 ]; do
    [ -S /var/run/airportd.sock ] && break
    sleep 0.2
    i=$((i + 1))
done
if ! ps auxww 2>/dev/null | grep -v grep | grep -q "/usr/libexec/airportd"; then
    echo "FAIL: airportd not live under launchd" >&2; exit 1
fi
echo "LIVE: /usr/libexec/airportd"

# Verify IO80211Family attached in kernel boot log & BSD interface
/usr/bin/log show --source kernel 2>/dev/null | grep -q "IO80211VirtualRadio" && echo "KEXT: IO80211VirtualRadio attached"

# Run CoreWLAN Objective-C probe (scan, neg WPA2, pos WPA2 4-way + CCMP, disassoc, WPA3, power)
/usr/local/bin/HB-L6-wifi-probe || exit 1

# Verify airportd structured os_log entries in logd
OUT=/tmp/hb-l6-wifi-log.txt
/usr/bin/log show --subsystem com.apple.airportd > "$OUT" 2>&1 || true
if ! grep -q "associated en0 to SSID=EdenOS-Lab-WPA2" "$OUT" || ! grep -q "4-way handshake" "$OUT"; then
    echo "FAIL: missing airportd os_log entries in logd" >&2
    cat "$OUT" >&2
    exit 1
fi
echo "OSLOG: com.apple.airportd verified ($(wc -l < "$OUT" | tr -d ' ') lines)"
echo "HB-L6-WIFI-GATE ALL-PASS"
EOF
chmod 755 "$STAGE/HB-L6-wifi-guest.sh"
install -m 755 "$STAGE/HB-L6-wifi-guest.sh" "$SYSROOT/usr/local/bin/HB-L6-wifi-guest.sh"

KC_SHA=$(sha "$SYSROOT/System/Library/Kernels/kernelcache")
KEXT_SHA=$(sha "$SYSROOT/System/Library/Extensions/IO80211Family.kext/Contents/MacOS/IO80211Family")
PLIST_KEXT_SHA=$(sha "$SYSROOT/System/Library/Extensions/IO80211Family.kext/Contents/Info.plist")
APD_SHA=$(sha "$SYSROOT/usr/libexec/airportd")
APD_PLIST_SHA=$(sha "$SYSROOT/System/Library/LaunchDaemons/com.apple.airportd.plist")
CW_SHA=$(sha "$SYSROOT/System/Library/Frameworks/CoreWLAN.framework/Versions/A/CoreWLAN")
PROBE_SHA=$(sha "$SYSROOT/usr/local/bin/HB-L6-wifi-probe")
GUEST_SHA=$(sha "$SYSROOT/usr/local/bin/HB-L6-wifi-guest.sh")

lock_release
trap - EXIT INT TERM

REQ="$FLEET/test-requests/HB-L6-wifi.md"
cat > "$REQ" << EOF
# HB-L6-wifi: Native IO80211Family + airportd + CoreWLAN Cold-Boot Gate

\`\`\`req
ready: yes
mode: serial
warm: no
timeout_s: 600
artifacts:
  System/Library/Kernels/kernelcache $KC_SHA
  System/Library/Extensions/IO80211Family.kext/Contents/MacOS/IO80211Family $KEXT_SHA
  System/Library/Extensions/IO80211Family.kext/Contents/Info.plist $PLIST_KEXT_SHA
  usr/libexec/airportd $APD_SHA
  System/Library/LaunchDaemons/com.apple.airportd.plist $APD_PLIST_SHA
  System/Library/Frameworks/CoreWLAN.framework/Versions/A/CoreWLAN $CW_SHA
  usr/local/bin/HB-L6-wifi-probe $PROBE_SHA
  usr/local/bin/HB-L6-wifi-guest.sh $GUEST_SHA
probes:
  /usr/local/bin/HB-L6-wifi-guest.sh => HB-L6-WIFI-GATE ALL-PASS
\`\`\`
EOF

echo "HB-L6-wifi: staged req=$REQ"
if [ "$RUN_MODE" = "--run" ]; then
    REQ_OUT="${REQ_OUT:-$ROOT/out/arm64-bulktest-wifi}" "$ROOT/tools/tests/req-run.sh" HB-L6-wifi --force
elif [ "$RUN_MODE" = "--dry" ]; then
    REQ_OUT="${REQ_OUT:-$ROOT/out/arm64-bulktest-wifi}" exec "$ROOT/tools/tests/req-run.sh" HB-L6-wifi --dry --force
fi
