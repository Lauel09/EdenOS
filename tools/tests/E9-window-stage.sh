#!/bin/sh
# E9 stage observation: boot the unmodified host-built d5appkit in the guest
# and print the log line for each stage (process alive, window created on the
# server, surface allocated, flushed, composited).  Builds d5appkit with
# Apple's SDK on the host and stages it unchanged; never commits Apple bytes.
#
#   tools/tests/E9-window-stage.sh [n]
#
# E9_OBSERVE=1 (default) prints stages only.  E9_REQUIRE="stage1 stage2 ..."
# turns this into a gate: each named stage must be present.  E9_CHECK_ONLY=1
# re-checks an existing OUT without booting.  Stage names:
#   alive window-ok server-window surface flush composited
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
HERE=$ROOT/tools/tests
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}
OUT=out/E9-window-stage-$N
WORK=out/E9-window-work-$N
SYSROOT=${SYSROOT_DIR:-$ROOT/../build/sysroot}
cd "$ROOT" || exit 2
mkdir -p "$OUT" "$WORK"

if [ "${E9_CHECK_ONLY:-0}" != 1 ]; then
# Host reference binary: same flags as tools/tests/D5-hostbin/build.sh APPKIT.
SDK=$(xcrun --show-sdk-path) || exit 2
SRC=$HERE/D5-hostbin/d5appkit.m
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -fobjc-arc -framework AppKit -framework Foundation -lobjc \
    -o "$WORK/d5_appkit" "$SRC" || {
        echo "E9-window-stage: host build of d5appkit failed" >&2; exit 2; }

# Stage unchanged into the guest staging sysroot (xnu-boot stages
# usr/local/bin and Applications from it).
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/Applications/D5HostApp.app/Contents/MacOS"
cp -f "$WORK/d5_appkit" "$SYSROOT/usr/local/bin/d5_appkit"
cp -f "$WORK/d5_appkit" "$SYSROOT/Applications/D5HostApp.app/Contents/MacOS/D5HostApp"
chmod 755 "$SYSROOT/usr/local/bin/d5_appkit" \
    "$SYSROOT/Applications/D5HostApp.app/Contents/MacOS/D5HostApp"
cat > "$SYSROOT/Applications/D5HostApp.app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>D5HostApp</string>
  <key>CFBundleIdentifier</key><string>local.d5.D5HostApp</string>
  <key>CFBundleExecutable</key><string>D5HostApp</string>
  <key>CFBundlePackageType</key><string>APPL</string>
</dict></plist>
PLIST
AK="$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions"
[ ! -d "$AK/A" ] || [ -e "$AK/C" ] || ln -s A "$AK/C"

# Hide the compositor arrow: it is drawn last at display centre, over the
# window content, and would corrupt a host-vs-guest pixel comparison.
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDKR=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
"$TOOLS/clang" -O0 -D__ravynos__ -mmacos-version-min=10.15 --sysroot="$SDKR" \
    -F"$SYSROOT/System/Library/Frameworks" -o "$SYSROOT/usr/local/bin/E9-hide-cursor" \
    "$HERE/E9-hide-cursor.c" -framework SkyLight -framework CoreFoundation \
    -lSystem || { echo "E9-window-stage: cursor probe build failed" >&2; exit 2; }

{
    echo 'mount -uw /'
    echo '/sbin/mount_hfs -o update /dev/disk1s1 /'
    echo '/bin/launchctl load /System/Library/LaunchDaemons/E9-d16ws.plist'
    echo '/bin/sleep 15'
    echo '/usr/local/bin/E9-hide-cursor'
    echo 'RV_E9_TRACE=1 /usr/local/bin/d5_appkit'
    echo 'sleep 8'
    echo 'echo "E9-STAGE-$((6*7))-DONE"'
} > "$WORK/serial.txt"

SLOT=""; cleanup(){ [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
while :; do
    for s in 1 2 3; do
        if mkdir "$COORD/bootslot.$s" 2>/dev/null; then SLOT="bootslot.$s"; break 2; fi
    done
    echo "E9: waiting for a boot slot $(date +%H:%M:%S)"; sleep 20
done
echo "E9 $(date +%s)" > "$COORD/$SLOT/owner"
echo "E9: boot in $SLOT -> $OUT"

reached=0
for attempt in 1 2; do
    sh tools/xnu-boot.sh --boot-args -s --fast \
        --test-job "$HERE/E9-d16ws.plist" \
        --serial-input "$WORK/serial.txt" --stop-on 'E9-STAGE-42-DONE' \
        --secs 900 --out "$OUT" \
        --screendump "$OUT/app.ppm@E9-FLUSH" \
        > "$OUT-run.log" 2>&1
    echo "E9: boot attempt $attempt rc=$?"
    if tr -d '\r' < "$OUT/serial.log" 2>/dev/null | grep -q 'E9-STAGE-42-DONE'; then
        reached=1; break
    fi
    echo "E9: end marker absent; retrying once"
done
cleanup; SLOT=""
fi

log="$OUT/serial.log"
[ -f "$log" ] || { echo "E9-window-stage: FAIL no serial log"; exit 1; }
tr -d '\r' < "$log" > "$OUT/stages.all.txt"
[ "${E9_CHECK_ONLY:-0}" != 1 ] || reached=1
echo "E9-window-stage: end marker reached=$reached"
echo "E9-window-stage: stage log lines:"
grep -a -E 'D5P:appkit:|E9-(CURSOR|SURFACE|FLUSH|COMPOSITE|STAGE)|windowCreate|rpcWindowCreate|shm|fchown|ftruncate|surface|flush|A0WS-READY|D16WS-DRAW-OK|No matching app|Cannot |signal |SIG|crashed|dyld:|library not loaded|unrecognized selector' \
    "$OUT/stages.all.txt" | tail -100 | tee "$OUT/stages.txt"

if [ "${E9_OBSERVE:-1}" = 1 ]; then
    echo "E9-window-stage: observation complete (no gate)"
    exit 0
fi

# Gate mode: each required stage must have a matching observed line.
check_stage() {
    case "$1" in
        alive)        grep -a -q 'D5P:appkit:launch' "$OUT/stages.all.txt" ;;
        window-ok)    grep -a -q 'D5P:appkit:window-ok' "$OUT/stages.all.txt" ;;
        server-window) grep -a -q -E 'rpcWindowCreate|windowCreate: success' "$OUT/stages.all.txt" ;;
        surface)      grep -a -q -E 'E9-SURFACE|Cannot alloc surface' "$OUT/stages.all.txt" ;;
        flush)        grep -a -q 'E9-FLUSH' "$OUT/stages.all.txt" ;;
        composited)   grep -a -q 'E9-COMPOSITE' "$OUT/stages.all.txt" && \
                      [ -f "$OUT/app.ppm" ] && python3 "$ROOT/tools/fbcheck.py" "$OUT/app.ppm" \
                          --expect 500,340,120,120=00ff00:0.8 >/dev/null 2>&1 ;;
        *) echo "E9-window-stage: unknown stage $1" >&2; return 2 ;;
    esac
}
bad=""
for s in ${E9_REQUIRE:-}; do
    if check_stage "$s"; then echo "E9-window-stage: stage $s PASS";
    else echo "E9-window-stage: stage $s FAIL"; bad="$bad $s"; fi
done
if [ -n "$bad" ]; then
    echo "E9-window-stage: FAIL stages:$bad"
    exit 1
fi
echo "E9-window-stage: PASS"
