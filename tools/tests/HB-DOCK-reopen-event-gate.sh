#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-DOCK-reopen-event-gate.sh -- Host macOS oracle + arm64 HVF desktop gate for
# P1-LIVE-82 (Dock reopen event delivery & exact-path process matching).
# Exercises Dock icon click after window close for Atlas, Alacritty, and Hex Fiend.
#
# Usage:
#   sh tools/tests/HB-DOCK-reopen-event-gate.sh [--arch arm64] [--host-only]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "DOCK-reopen-event" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/nsapplication_reopen_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
[ -d "$HOST_SDK" ] || gate_die "macOS SDK not found"

mkdir -p "$GATE_OUT"
HOST_BIN="$GATE_OUT/nsapplication_reopen_host"
HOST_OUT="$GATE_OUT/host.probe.out"

gate_info "[host] Compiling macOS oracle apitest"
xcrun clang -isysroot "$HOST_SDK" -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

gate_info "[host] Running macOS oracle apitest"
"$HOST_BIN" > "$HOST_OUT" 2>&1 || {
    cat "$HOST_OUT" >&2
    gate_die "[host] macOS oracle apitest FAILED (test must pass on macOS first)"
}
cat "$HOST_OUT"
grep -q "^SUMMARY: PASS=[0-9][0-9]* FAIL=0 FAILS=0$" "$HOST_OUT" \
    || gate_die "[host] macOS oracle did not report FAILS=0"
echo "CHECK host_oracle_pass: PASS"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "GATE-OK: DOCK-reopen-event host FAILS=0"
    exit 0
fi

[ "$GATE_ARCHES" = "arm64" ] \
    || gate_die "Guest VM boots are restricted to --arch arm64 only (got: $GATE_ARCHES)"

find_edk2() {
    _qbin="$1"
    _fname="$2"
    _qdir=$(dirname -- "$_qbin")
    for _cand in \
        "$_qdir/../share/qemu/$_fname" \
        "/usr/local/share/qemu/$_fname" \
        "/usr/share/qemu/$_fname" \
        "/usr/share/edk2/aarch64/$_fname" \
        "/usr/share/edk2/ovmf/$_fname"; do
        if [ -r "$_cand" ]; then
            echo "$_cand"
            return 0
        fi
    done
    return 1
}

BOOTSLOT=""
acquire_bootslot() {
    while true; do
        for _s in "$GATE_COORD/bootslot.1" "$GATE_COORD/bootslot.2"; do
            if mkdir "$_s" 2>/dev/null; then
                BOOTSLOT="$_s"
                printf '%s %s %s\n' "$GATE_ID" "$$" "$(date)" > "$BOOTSLOT/owner"
                return 0
            fi
            _o=$(awk '{print $2; exit}' "$_s/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$_s"
            fi
        done
        sleep 2
    done
}

release_bootslot() {
    if [ -n "$BOOTSLOT" ]; then
        rm -rf "$BOOTSLOT"
        BOOTSLOT=""
    fi
}

_out="$GATE_OUT/arm64"
mkdir -p "$_out"
gate_arch_vars "arm64"
_sys="$EDEN_SYSROOT"

_qbin=$(command -v qemu-system-aarch64 2>/dev/null || true)
[ -n "$_qbin" ] || gate_die "qemu-system-aarch64 not found in PATH"
_edk2=$(find_edk2 "$_qbin" "edk2-aarch64-code.fd") || gate_die "edk2-aarch64-code.fd not found"

cleanup_gate() {
    if [ -f "$_out/qemu.pid" ]; then
        _qp=$(cat "$_out/qemu.pid" 2>/dev/null || true)
        if [ -n "$_qp" ]; then
            kill "$_qp" 2>/dev/null || true
        fi
        rm -f "$_out/qemu.pid"
    fi
    rm -f "$_out/qmp.in" "$_out/qmp.out" "$_out/gate.esp.img" "$_out/gate.hfs.img" "$_out/gate.img"
    release_bootslot
}

resolve_sdk() {
    if [ -d "$EDEN_SDK/usr/include" ]; then
        echo "$EDEN_SDK"
        return 0
    fi
    if [ -d "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk/usr/include" ]; then
        echo "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
        return 0
    fi
    echo "$EDEN_SYSROOT"
}

# 1. Cross-compile stock-SDK apitest for arm64
_probe_bin="$_out/nsapplication_reopen_probe"
gate_info "[arm64] Cross-compiling stock-SDK apitest"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$_probe_bin"
gate_verify_bin "arm64" "$_probe_bin"

# 1b. Cross-compile Dock from $GATE_ROOT so worktree / before-proof tests this tree's Dock
_clang="$GATE_TC/usr/bin/clang"
_ld="$GATE_TC/usr/bin/ld64"
[ -x "$_clang" ] || gate_die "EdenOS clang missing: $_clang"
_sdk=$(resolve_sdk)
_dock_bin="$_out/Dock"
gate_info "[arm64] Building Dock from $GATE_ROOT/CoreServices/Dock"
"$_clang" --target=arm64-apple-darwin20 --sysroot="$_sdk" -mmacos-version-min=10.15 \
    -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-deprecated-declarations \
    -I"$GATE_ROOT/CoreServices/Dock" \
    -I"$GATE_ROOT/CoreServices/SkyLightServer" \
    -I"$GATE_ROOT/Frameworks" \
    -I"$GATE_ROOT/include" \
    -I"$_sys/usr/include" \
    -iframework "$_sdk/System/Library/Frameworks" \
    -iframework "$_sys/System/Library/Frameworks" \
    -iframework "$_sys/System/Library/PrivateFrameworks" \
    --ld-path="$_ld" \
    -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
    -F"$_sys/System/Library/Frameworks" \
    -F"$_sys/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
    -F"$_sys/System/Library/PrivateFrameworks" \
    -o "$_dock_bin" \
    "$GATE_ROOT/CoreServices/Dock"/*.m \
    "$GATE_ROOT/CoreServices/Dock"/*.c \
    -lHarmonyShellUI -lSystem -lobjc -lpthread \
    -framework Foundation -framework CoreFoundation -framework CoreGraphics \
    -framework CoreText -framework CoreUI \
    -framework IOSurface -framework IOKit -framework SkyLight \
    -framework CoreServices -framework LaunchServices \
    > "$_out/build-dock.log" 2>&1 || {
    cat "$_out/build-dock.log" >&2
    gate_die "[arm64] Dock build failed"
}
chmod 755 "$_dock_bin"
gate_verify_bin "arm64" "$_dock_bin"

# 1c. Cross-compile minimal untitled SkyLight helper (simulates surviving helper backing window)
_helper_src="$_out/dock_untitled_helper.m"
_helper_bin="$_out/dock_untitled_helper"
cat > "$_helper_src" << 'EOF'
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <IOSurface/IOSurfaceRef.h>
#import <signal.h>
#import <stdint.h>
#import <stdio.h>
#import <unistd.h>
#import "SkyLight.h"

static volatile sig_atomic_t g_stop = 0;
static void on_term(int sig) { (void)sig; g_stop = 1; }

int main(void) {
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
    CGSConnectionID cid = SLSMainConnectionID();
    if (!cid)
        return 1;
    CGRect rect = CGRectMake(40.0, 60.0, 200.0, 160.0);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != 0 || !rgn)
        return 2;
    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        SLSReleaseRegion(rgn);
        return 3;
    }
    SLSReleaseRegion(rgn);
    int w = 200, h = 160, bpe = 4, bpr = w * bpe;
    int32_t pf = (int32_t)'BGRA';
    CFNumberRef cfW = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef cfH = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef cfBpe = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef cfBpr = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
    CFNumberRef cfPf = CFNumberCreate(NULL, kCFNumberSInt32Type, &pf);
    const void *keys[5] = {
        kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement,
        kIOSurfaceBytesPerRow, kIOSurfacePixelFormat
    };
    const void *vals[5] = { cfW, cfH, cfBpe, cfBpr, cfPf };
    CFDictionaryRef props = CFDictionaryCreate(
        NULL, keys, vals, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef surf = IOSurfaceCreate(props);
    CFRelease(props);
    CFRelease(cfW); CFRelease(cfH); CFRelease(cfBpe); CFRelease(cfBpr); CFRelease(cfPf);
    if (surf) {
        SLSSetWindowSurface(cid, wid, surf);
    }
    SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
    while (!g_stop)
        usleep(100000);
    SLSOrderWindow(cid, wid, 0, 0);
    SLSReleaseWindow(cid, wid);
    if (surf)
        CFRelease(surf);
    return 0;
}
EOF
"$_clang" --target=arm64-apple-darwin20 --sysroot="$_sdk" -mmacos-version-min=10.15 \
    -O2 -Wall -Wextra -Wno-nullability-completeness -Wno-deprecated-declarations \
    -I"$GATE_ROOT/CoreServices/SkyLightServer" \
    -I"$GATE_ROOT/Frameworks/SkyLight" \
    -I"$GATE_ROOT/Frameworks" \
    -I"$GATE_ROOT/include" \
    -iframework "$_sdk/System/Library/Frameworks" \
    -iframework "$_sys/System/Library/Frameworks" \
    -iframework "$_sys/System/Library/PrivateFrameworks" \
    --ld-path="$_ld" \
    -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
    -F"$_sys/System/Library/Frameworks" \
    -F"$_sys/System/Library/PrivateFrameworks" \
    -o "$_helper_bin" "$_helper_src" \
    -lSystem -lobjc -framework CoreFoundation -framework CoreGraphics \
    -framework IOSurface -framework SkyLight \
    > "$_out/build-helper.log" 2>&1 || {
    cat "$_out/build-helper.log" >&2
    gate_die "[arm64] dock_untitled_helper build failed"
}
chmod 755 "$_helper_bin"
gate_verify_bin "arm64" "$_helper_bin"

# 2. Build a temporary staging root and boot image
gate_info "[arm64] Staging binaries and building cold boot image"
gate_acquire_lock
_stage="$_out/stage-root"
rm -rf "$_stage"
cp -a "$_sys" "$_stage"
mkdir -p "$_stage/usr/local/bin" "$_stage/System/Library/CoreServices/Dock.app/Contents/MacOS"
cp -f "$_dock_bin" "$_stage/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
chmod 755 "$_stage/System/Library/CoreServices/Dock.app/Contents/MacOS/Dock"
if [ -f "$GATE_ROOT/CoreServices/Dock/Info.plist" ]; then
    cp -f "$GATE_ROOT/CoreServices/Dock/Info.plist" "$_stage/System/Library/CoreServices/Dock.app/Contents/Info.plist"
fi
cp -f "$_probe_bin" "$_stage/usr/local/bin/nsapplication_reopen_probe"
chmod +x "$_stage/usr/local/bin/nsapplication_reopen_probe"
cp -f "$_helper_bin" "$_stage/usr/local/bin/dock_untitled_helper"
chmod +x "$_stage/usr/local/bin/dock_untitled_helper"

sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
    --root "$_stage" --boot-args "serial=3" \
    -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1 || {
    tail -n 40 "$_out/mkimage.log" >&2
    rm -rf "$_stage"
    gate_release_lock
    gate_die "[arm64] mkimage.sh failed"
}
rm -rf "$_stage"
gate_release_lock

trap cleanup_gate INT TERM EXIT

acquire_bootslot
gate_info "[arm64] Booting QEMU HVF (2560x1600) for P1-LIVE-82 Dock reopen live checks (slot=$BOOTSLOT)"

_driver="$GATE_ROOT/tools/tests/desktop-e2e/dock_reopen_driver.py"
[ -f "$_driver" ] || gate_die "Missing driver script: $_driver"

run_with_timeout() {
    _secs="$1"
    shift
    if command -v timeout >/dev/null 2>&1; then
        timeout "$_secs" "$@"
    elif command -v gtimeout >/dev/null 2>&1; then
        gtimeout "$_secs" "$@"
    else
        perl -e 'alarm shift @ARGV; exec @ARGV or die "exec: $!"' "$_secs" "$@"
    fi
}

run_with_timeout 900 python3 "$_driver" \
    --out "$_out" \
    --qemu "$_qbin" \
    --edk2 "$_edk2" \
    --root "$GATE_ROOT"

# Filter only the 5 intentional kill -SEGV child-crash lines for P2-LIVE-62
# (by exact recorded PID) before running the strict fatal-marker serial scan.
_serial_check_log="$_out/serial.clean.log"
if [ -s "$_out/expected_crash_pids.txt" ]; then
    python3 - "$_out/serial.clean.log" "$_out/expected_crash_pids.txt" "$_out/serial.filtered.log" << 'PYEOF'
import re, sys
ser_in, pids_in, ser_out = sys.argv[1], sys.argv[2], sys.argv[3]
pids = [ln.strip() for ln in open(pids_in) if ln.strip().isdigit()]
pat = None
if pids:
    alt = "|".join(re.escape(p) for p in pids)
    pat = re.compile(
        rf"(\[kernel\] ERROR: pid ({alt}) \([^)]*\) killed by signal 11 \(SIGSEGV\))"
        rf"|(ReportCrash: wrote .*\(pid=({alt}) sig=SIGSEGV )"
    )
with open(ser_in, "r", encoding="utf-8", errors="replace") as fin, \
     open(ser_out, "w", encoding="utf-8") as fout:
    for ln in fin:
        if pat and pat.search(ln):
            continue
        fout.write(ln)
PYEOF
    _serial_check_log="$_out/serial.filtered.log"
fi

gate_assert_serial_clean "$_serial_check_log"
gate_diff_compare "$HOST_OUT" "$_out/eden.probe.out" "arm64"

_live_fails=$(grep -c ": FAIL" "$_out/live.checks.out" 2>/dev/null || true)
[ "$_live_fails" -eq 0 ] || gate_die "[arm64] Live Dock reopen checks FAILED ($_live_fails failures)"

grep -q "^CHECK dock_child_quit_crash_cycle: PASS" "$_out/live.checks.out" \
    || gate_die "[arm64] Missing or failed P2-LIVE-62 5-quit+5-crash Dock child cycle"
grep -q "^CHECK zero_zombies: PASS .*dock_zombies=0 total_zombies=0" "$_out/live.checks.out" \
    || gate_die "[arm64] Missing or failed P2-LIVE-62 dock_zombies=0 total_zombies=0 check"

echo "GATE-OK: DOCK-reopen-event arm64 FAILS=0"
