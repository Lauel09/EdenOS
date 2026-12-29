#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-67-cpu-perf-gate.sh -- P1-LIVE-67 CPU desktop drawing frame-time gate (tier1).
#
# A program inside EdenOS (the AppKit dirty-rect helper) redraws a 64x64 pt area at 60 Hz
# while SkyLightServer logs `NEON-CA perf` lines for the `appkit_dirty_rect` scenario; the
# probe enforces the frame budgets (avg <= 8.0 ms, p99 <= 16.7 ms). No mouse, no keyboard,
# no screenshots.
#
# Usage:
#   sh tools/tests/HB-P1-LIVE-67-cpu-perf-gate.sh --self-test
#   sh tools/tests/HB-P1-LIVE-67-cpu-perf-gate.sh --host-only
#   sh tools/tests/HB-P1-LIVE-67-cpu-perf-gate.sh --arch arm64 [--runs 3] [--smp 4]
#
# Environment:
#   EDEN_GUI_BREAK=frame_budget   Inject a synthetic slow frame; gate must FAIL.
#   EDEN_PERF_SIMULATE_BUSY=1     Force busy-host guard; gate exits 2 (NOT MEASURED).

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
ARCH_ARG="arm64"
RUNS=3
SMP="${EDEN_PERF_SMP:-4}"
HIDPI="${EDEN_PERF_HIDPI:-2}"
JSON_OUT=""
MAX_LOAD=""
REUSE_IMG_DIR=""
SAVE_RUN_LOG=""

while [ "$#" -gt 0 ]; do
    case "$1" in
        --self-test|--host-only)
            SELF_TEST=1
            shift
            ;;
        --arch)
            [ "$#" -ge 2 ] || gate_die "--arch requires arm64"
            ARCH_ARG="$2"
            shift 2
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            shift
            ;;
        --runs)
            [ "$#" -ge 2 ] || gate_die "--runs requires a positive integer"
            RUNS="$2"
            shift 2
            ;;
        --smp)
            [ "$#" -ge 2 ] || gate_die "--smp requires a positive integer"
            SMP="$2"
            shift 2
            ;;
        --hidpi)
            [ "$#" -ge 2 ] || gate_die "--hidpi requires 1 or 2"
            HIDPI="$2"
            shift 2
            ;;
        --json-out)
            [ "$#" -ge 2 ] || gate_die "--json-out requires a path"
            JSON_OUT="$2"
            shift 2
            ;;
        --max-load)
            [ "$#" -ge 2 ] || gate_die "--max-load requires a numeric threshold"
            MAX_LOAD="$2"
            shift 2
            ;;
        --reuse-img-dir)
            [ "$#" -ge 2 ] || gate_die "--reuse-img-dir requires a directory"
            REUSE_IMG_DIR="$2"
            shift 2
            ;;
        --save-run-log)
            [ "$#" -ge 2 ] || gate_die "--save-run-log requires a path"
            SAVE_RUN_LOG="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [--self-test | --host-only | --arch arm64] [--runs 3] [--smp 4] [--json-out PATH] [--max-load N]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$SELF_TEST" = 1 ]; then
    gate_init "P1-LIVE-67-cpu-perf" --arch "$ARCH_ARG" --host-only
else
    [ "$ARCH_ARG" = "arm64" ] || gate_die "Live P1-LIVE-67 CPU perf gate runs on --arch arm64 only (use --self-test for host unit suite)"
    gate_init "P1-LIVE-67-cpu-perf" --arch "$ARCH_ARG"
fi

PROBE="$GATE_ROOT/tools/tests/desktop-e2e/cpu_perf_probe.py"
[ -f "$PROBE" ] || gate_die "Missing probe: $PROBE"

if [ -z "$JSON_OUT" ]; then
    if [ "$SELF_TEST" = 1 ]; then
        JSON_OUT="$GATE_OUT/p1-live-67-cpu-perf-selftest.json"
    else
        JSON_OUT="$GATE_BUILD/evidence/p1-live-67-cpu-perf-${ARCH_ARG}.json"
    fi
fi

if [ "$SELF_TEST" = 1 ]; then
    gate_info "Running host-only P1-LIVE-67 self-test (no VM)"
    python3 -m py_compile "$PROBE"
    echo "CHECK cpu-perf-py-compile: PASS"
    python3 "$PROBE" --self-test --smp "$SMP" --json-out "$JSON_OUT" || gate_die "self-test failed"
    gate_info "PASS (host-only self-test; JSON: $JSON_OUT)"
    exit 0
fi

# --- Live nightly arm64 HVF measurement (default 2x) ---
MAX_LOAD_ARGS=""
if [ -n "$MAX_LOAD" ]; then
    MAX_LOAD_ARGS="--max-load $MAX_LOAD"
fi
gate_info "Checking host load before booting arm64 HVF runs (runs=$RUNS smp=$SMP)"
busy_rc=0
# shellcheck disable=SC2086
python3 "$PROBE" --check-host-busy --smp "$SMP" $MAX_LOAD_ARGS || busy_rc=$?
if [ "$busy_rc" -eq 2 ]; then
    echo "CHECK cpu-perf-verdict: NOT MEASURED reason=busy_host smp=$SMP"
    gate_info "Host is busy — reporting NOT MEASURED (exit 2, never PASS)"
    exit 2
elif [ "$busy_rc" -ne 0 ]; then
    gate_die "Host load check failed unexpectedly (rc=$busy_rc)"
fi

T=$(mktemp -d /tmp/eden-p1-live-67.XXXXXX)
cleanup() {
    rm -rf "${T:?}"
}
trap cleanup EXIT
trap 'exit 130' INT TERM HUP

# Build the AppKit small-dirty-rect helper; it measures AppKit double-buffering &
# dirty-rect flushing directly (no pointer involved).
cat > "$T/p1_live67_appkit_dirty.m" <<'OBJC'
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

@interface P1DirtyView : NSView
@property (nonatomic, assign) uint32_t tick;
@end

@implementation P1DirtyView
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)dirtyRect {
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    if (!ctx) return;
    if (self.tick == 0) {
        CGContextSetRGBFillColor(ctx, 0.18, 0.22, 0.28, 1.0);
        CGContextFillRect(ctx, NSRectToCGRect([self bounds]));
    }
    CGFloat r = (CGFloat)((self.tick * 29u + 40u) & 0xFFu) / 255.0;
    CGFloat g = (CGFloat)((self.tick * 53u + 80u) & 0xFFu) / 255.0;
    CGFloat b = (CGFloat)((self.tick * 97u + 120u) & 0xFFu) / 255.0;
    CGContextSetRGBFillColor(ctx, r, g, b, 1.0);
    CGContextFillRect(ctx, NSRectToCGRect(dirtyRect));
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp finishLaunching];
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(220, 100, 800, 600)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [win setTitle:@"AppKit Dirty Rect Perf"];
        [win setOpaque:YES];
        P1DirtyView *v = [[P1DirtyView alloc] initWithFrame:NSMakeRect(0, 0, 800, 600)];
        v.tick = 0;
        [win setContentView:v];
        [win makeKeyAndOrderFront:nil];
        [v displayRectIgnoringOpacity:[v bounds]];
        fprintf(stderr, "P1_LIVE67_APPKIT_READY\n");
        fflush(stderr);

        NSRect smallRect = NSMakeRect(368, 268, 64, 64);
        for (uint32_t i = 1; i <= 90; i++) {
            v.tick = i;
            [v displayRectIgnoringOpacity:smallRect];
            usleep(16000);
        }
        [win close];
        fprintf(stderr, "P1_LIVE67_APPKIT_DONE\n");
        fflush(stderr);
    }
    return 0;
}
OBJC

_sys="$GATE_BUILD/sysroot-arm64"
_sdk="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
_tc="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
PROBE_BIN="$T/p1_live67_appkit_dirty"
"$_tc/clang" -arch arm64 --target=arm64-apple-darwin -fobjc-exceptions -fobjc-arc -O2 \
    -Wno-deprecated-declarations -Wno-ignored-pragmas -Wno-nullability-completeness \
    -mmacosx-version-min=10.15 --sysroot="$_sdk" --ld-path="$_tc/ld64" \
    -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
    -isystem "$_sys/usr/include" \
    -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
    -F"$_sys/System/Library/Frameworks" \
    -F"$_sys/System/Library/PrivateFrameworks" \
    "$T/p1_live67_appkit_dirty.m" \
    -framework Foundation -framework AppKit -framework CoreGraphics \
    -framework CoreFoundation -lobjc -lSystem \
    -o "$PROBE_BIN" > "$T/build-appkit-probe.log" 2>&1 \
    || { tail -n 40 "$T/build-appkit-probe.log" >&2 || true; gate_die "Failed to build AppKit dirty-rect helper"; }
gate_verify_bin arm64 "$PROBE_BIN"

case "$HIDPI" in
    1) PRESET="1280x800" ;;
    2) PRESET="2560x1600" ;;
    *) gate_die "--hidpi must be 1 or 2 (got $HIDPI)" ;;
esac

if [ -n "$REUSE_IMG_DIR" ]; then
    IMG_DIR="$REUSE_IMG_DIR"
    gate_info "Reusing prepared arm64 ${HIDPI}x ($PRESET) disk image from $IMG_DIR"
else
    gate_info "Preparing arm64 ${HIDPI}x ($PRESET) disk image (once for $RUNS runs)"
    IMG_DIR="$T/img"
    mkdir -p "$IMG_DIR"
    GATE_VM_SIZE="$PRESET" GATE_VM_HIDPI="$HIDPI" \
        gate_vm_image "$IMG_DIR" "$PROBE_BIN:/usr/local/bin/p1_live67_appkit_dirty"
fi

RUN_ARGS=""
r=1
while [ "$r" -le "$RUNS" ]; do
    gate_info "Run $r/$RUNS (arm64 HVF ${HIDPI}x $PRESET, smp=$SMP)"
    OUT="$T/run-$r"
    mkdir -p "$OUT"
    drive_rc=0
    /usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUT" "$IMG_DIR" <<'PY' || drive_rc=$?
import sys
from pathlib import Path

lib, out, img = sys.argv[1:4]
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

with EdenVM(img, out) as vm:
    vm.run("echo appkit_dirty_rect >/tmp/.eden_perf_reset 2>/dev/null || true")
    rc, text = vm.run(
        "/usr/local/bin/p1_live67_appkit_dirty >/dev/console 2>&1; echo P1_DONE_RC=$?",
        timeout=30,
    )
    vm.check("appkit-dirty-rect-ran", "P1_DONE_RC=0" in text, f"tail={text.strip()[-80:]}")
    vm.serial.pump(2.0)
    sys.exit(vm.finish())
PY
    if [ "$drive_rc" -ne 0 ]; then
        echo "--- run-$r serial tail ---" >&2
        tail -n 40 "$OUT/serial.log" >&2 || true
        gate_die "Run $r driver exited rc=$drive_rc (see $OUT/serial.log)"
    fi
    gate_assert_serial_clean "$OUT/serial.log"

    RUN_LOG="$T/run-$r.log"
    cp "$OUT/serial.log" "$RUN_LOG"
    if [ -n "$SAVE_RUN_LOG" ]; then
        if [ "$RUNS" -eq 1 ]; then
            cp "$RUN_LOG" "$SAVE_RUN_LOG"
        else
            cp "$RUN_LOG" "${SAVE_RUN_LOG}.${r}"
        fi
    fi
    RUN_ARGS="$RUN_ARGS --run-log $RUN_LOG"
    r=$((r + 1))
done

gate_info "Evaluating median-of-$RUNS appkit_dirty_rect frame-time budgets"
eval_rc=0
# shellcheck disable=SC2086
python3 "$PROBE" --smp "$SMP" --json-out "$JSON_OUT" $MAX_LOAD_ARGS $RUN_ARGS || eval_rc=$?
if [ "$eval_rc" -eq 2 ]; then
    gate_info "NOT MEASURED (busy host; exit 2, never PASS)"
    exit 2
elif [ "$eval_rc" -ne 0 ]; then
    gate_die "CPU frame-time budget check FAILED (rc=$eval_rc; JSON: $JSON_OUT)"
fi

gate_info "PASS (JSON: $JSON_OUT)"
exit 0
