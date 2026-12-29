#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-67-cpu-perf-gate.sh -- P1-LIVE-67 CPU desktop drawing frame-time
# & app launch timing gate (tier1).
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
GUI_PROBES="$GATE_ROOT/tools/tests/desktop-e2e/gui_probes.py"
[ -f "$PROBE" ] || gate_die "Missing probe: $PROBE"
[ -f "$GUI_PROBES" ] || gate_die "Missing gui_probes: $GUI_PROBES"

if [ -z "$JSON_OUT" ]; then
    if [ "$SELF_TEST" = 1 ]; then
        JSON_OUT="$GATE_OUT/p1-live-67-cpu-perf-selftest.json"
    else
        JSON_OUT="$GATE_BUILD/evidence/p1-live-67-cpu-perf-${ARCH_ARG}.json"
    fi
fi

if [ "$SELF_TEST" = 1 ]; then
    gate_info "Running host-only P1-LIVE-67 self-test (no VM)"
    python3 -m py_compile "$PROBE" "$GUI_PROBES"
    echo "CHECK cpu-perf-py-compile: PASS"

    python3 "$PROBE" --self-test --smp "$SMP" --json-out "$JSON_OUT"

    # Verify gui_probes.py exposes frame_budget in EDEN_GUI_BREAK and wires cpu_perf_probe.
    python3 - "$GUI_PROBES" "$SMP" <<'PY'
import importlib.util
import os
import sys
from pathlib import Path

gui_probes_path = Path(sys.argv[1]).resolve()
smp = int(sys.argv[2])
spec = importlib.util.spec_from_file_location("gui_probes", gui_probes_path)
gp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gp)

doc_ok = "frame_budget" in (gp.__doc__ or "")
probe_mod = gp._load_cpu_perf_probe()
logs = [probe_mod._build_synthetic_run_log(i) for i in range(3)]

clean = gp.evaluate_cpu_perf_runs(
    logs,
    smp=smp,
    inject_fault=False,
    load1_override=0.5,
    cpu_count_override=8,
    simulate_busy_override=False,
)
broken = gp.evaluate_cpu_perf_runs(
    logs,
    smp=smp,
    inject_fault=True,
    load1_override=0.5,
    cpu_count_override=8,
    simulate_busy_override=False,
)
ok = (
    doc_ok
    and hasattr(gp.Probes, "cpu_perf_budget")
    and clean["verdict"] == "PASS"
    and broken["verdict"] == "FAIL"
    and "window_drag" in broken["failing_scenarios"]
)
print(
    f"CHECK gui-probes-frame-budget-hook: {'PASS' if ok else 'FAIL'} "
    f"doc={int(doc_ok)} clean={clean['verdict']} broken={broken['verdict']}"
)
sys.exit(0 if ok else 1)
PY

    gate_info "PASS (host-only self-test; JSON: $JSON_OUT)"
    exit 0
fi

# --- Live nightly arm64 HVF measurement (3 runs at 2x default launcher options) ---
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
SLOT=""
QPID=""
STAGED_APPKIT_PROBE=""
cleanup() {
    if [ -n "$QPID" ]; then
        kill "$QPID" 2>/dev/null || true
        wait "$QPID" 2>/dev/null || true
    fi
    [ -z "$STAGED_APPKIT_PROBE" ] || rm -f "$STAGED_APPKIT_PROBE"
    [ -z "$SLOT" ] || rm -rf "${GATE_COORD:?}/bootslot.${SLOT:?}"
    rm -rf "${T:?}"
}
trap cleanup EXIT
trap 'exit 130' INT TERM HUP

n=0
while [ -z "$SLOT" ]; do
    for i in ${BOOT_SLOTS:-1 2}; do
        if mkdir "$GATE_COORD/bootslot.$i" 2>/dev/null; then
            SLOT="$i"
            break
        fi
    done
    [ -z "$SLOT" ] || break
    n=$((n + 1))
    [ "$n" -lt 300 ] || gate_die "No free boot slot in $GATE_COORD"
    sleep 2
done
printf 'P1-LIVE-67-cpu-perf %s %s\n' "$$" "$(date)" > "$GATE_COORD/bootslot.$SLOT/owner"

case "$HIDPI" in
    1) PRESET="1280x800" ;;
    2) PRESET="2560x1600" ;;
    *) gate_die "--hidpi must be 1 or 2 (got $HIDPI)" ;;
esac

if [ -n "$REUSE_IMG_DIR" ]; then
    IMG_DIR="$REUSE_IMG_DIR"
    gate_info "Reusing prepared arm64 ${HIDPI}x ($PRESET) disk image from $IMG_DIR"
else
    # Build inline AppKit small-dirty-rect helper so appkit_dirty_rect measures
    # AppKit double-buffering & dirty-rect flushing directly.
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
    mkdir -p "$_sys/usr/local/bin"
    STAGED_APPKIT_PROBE="$_sys/usr/local/bin/p1_live67_appkit_dirty"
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
        -o "$STAGED_APPKIT_PROBE" > "$T/build-appkit-probe.log" 2>&1 \
        || { tail -n 40 "$T/build-appkit-probe.log" >&2 || true; gate_die "Failed to build AppKit dirty-rect helper"; }

    gate_info "Preparing arm64 ${HIDPI}x ($PRESET) disk image from current sysroot (once for $RUNS runs)"
    IMG_DIR="$T/img"
    mkdir -p "$IMG_DIR"
    sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
        --arch arm64 --autologin --headless --img-dir "$IMG_DIR" --prepare-img \
        --preset "$PRESET" --hidpi "$HIDPI" --smp "$SMP" > "$T/prepare-img.log" 2>&1 \
        || { tail -n 30 "$T/prepare-img.log" >&2 || true; gate_die "Failed to prepare arm64 disk image"; }
    rm -f "$STAGED_APPKIT_PROBE"
    STAGED_APPKIT_PROBE=""
fi

RUN_ARGS=""
r=1
while [ "$r" -le "$RUNS" ]; do
    gate_info "Run $r/$RUNS (arm64 HVF ${HIDPI}x $PRESET, smp=$SMP)"
    SER="$T/serial-$r.log"
    RUN_LOG="$T/run-$r.log"
    QMP="$T/qmp-$r"
    SHOTS="$T/shots-$r"
    mkdir -p "$SHOTS"
    mkfifo "${QMP}.in" "${QMP}.out"

    sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
        --arch arm64 --autologin --headless --img-dir "$IMG_DIR" --reuse-img \
        --preset "$PRESET" --hidpi "$HIDPI" --smp "$SMP" \
        --qmp "pipe:$QMP" --serial-log "$SER" > "$T/qemu-$r.log" 2>&1 </dev/null &
    QPID=$!

    drive_rc=0
    timeout 400 python3 - "$GATE_ROOT" "$QMP" "$SER" "$SHOTS" "$RUN_LOG" "$HIDPI" <<'PY' \
        > "$T/driver-$r.log" 2>&1 || drive_rc=$?
import re
import sys
import time
from pathlib import Path

gate_root = Path(sys.argv[1]).resolve()
qmp_sock = sys.argv[2]
serial_path = Path(sys.argv[3])
shots_dir = Path(sys.argv[4])
run_log_path = Path(sys.argv[5])

sys.dont_write_bytecode = True
sys.path.insert(0, str(gate_root / "tools/tests/desktop-e2e"))
from gui_probes import dock_tile_pos, parse_dock_layout  # noqa: E402
from qmp_driver import PANIC_PATTERNS, QMPDriver  # noqa: E402

SCALE = int(sys.argv[6])
W, H = 1280, 800
PARK = (1180, 400)


def read_serial() -> str:
    return serial_path.read_text(encoding="utf-8", errors="replace") if serial_path.exists() else ""


def check_panic(text: str) -> None:
    for pat in PANIC_PATTERNS:
        if pat in text:
            raise RuntimeError(f"guest panicked ({pat})")


def wait_serial(pattern: str, start: int, timeout: float):
    rx = re.compile(pattern)
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        txt = read_serial()
        check_panic(txt)
        m = rx.search(txt[start:])
        if m:
            return m
        time.sleep(0.05)
    return None


def crop_center(q: QMPDriver, tag: str) -> bytes:
    path = shots_dir / f"{tag}.ppm"
    q.execute("screendump", {"filename": str(path)})
    data = path.read_bytes()
    n = W * H * SCALE * SCALE * 3
    frame = data[len(data) - n:]
    row = W * SCALE * 3
    x0, y0, x1, y1 = 180 * SCALE, 80 * SCALE, 1100 * SCALE, 660 * SCALE
    return b"".join(frame[y * row + x0 * 3:y * row + x1 * 3:12] for y in range(y0, y1, 8))


def glide(q: QMPDriver, pos, x: float, y: float, steps: int = 8, dt: float = 0.012):
    x0, y0 = pos
    for i in range(1, steps + 1):
        q.move_abs(x0 + (x - x0) * i / steps, y0 + (y - y0) * i / steps)
        time.sleep(dt)
    return (x, y)


def click_at(q: QMPDriver, pos, x: float, y: float):
    pos = glide(q, pos, x, y, steps=4, dt=0.01)
    q.button("left", True)
    time.sleep(0.04)
    q.button("left", False)
    time.sleep(0.06)
    return pos


q = QMPDriver.connect_pipe(qmp_sock)
pos = PARK
launch_lines = []

if not wait_serial(r"LOGINWINDOW: desktop session ready", 0, 90.0):
    raise RuntimeError("timed out waiting for LOGINWINDOW: desktop session ready")
if not wait_serial(r"DOCK-LAYOUT\s+\{", 0, 15.0):
    raise RuntimeError("timed out waiting for Dock DOCK-LAYOUT line")
dock_layout = parse_dock_layout(read_serial())
DOCK_ALACRITTY, DOCK_Y = dock_tile_pos(dock_layout, "Alacritty")
DOCK_SETTINGS, _ = dock_tile_pos(dock_layout, "System Settings")
try:
    DOCK_FILER, _ = dock_tile_pos(dock_layout, "Filer")
except RuntimeError:
    DOCK_FILER, _ = dock_tile_pos(dock_layout, "Atlas")
time.sleep(2.5)
q.move_abs(*PARK)
time.sleep(0.3)


def measure_launch(app_name: str, dock_x: int, expect_new_win: bool = True):
    global pos
    before_img = crop_center(q, f"pre_{app_name.replace(' ', '_')}")
    n0 = len(read_serial())
    t0 = time.monotonic()
    pos = click_at(q, pos, dock_x, DOCK_Y)
    pos = glide(q, pos, *PARK, steps=3, dt=0.01)
    win_bounds = None
    end = t0 + 12.0
    drawn_ms = None
    while time.monotonic() < end:
        txt = read_serial()
        check_panic(txt)
        if expect_new_win and win_bounds is None:
            for m in re.finditer(r"30263 create wid=(\d+) bounds=(\d+),(\d+),(\d+),(\d+)", txt[n0:]):
                w_pt = int(m.group(4)) / SCALE
                h_pt = int(m.group(5)) / SCALE
                if w_pt >= 200.0 and h_pt >= 200.0:
                    win_bounds = (
                        int(m.group(1)),
                        int(m.group(2)) / SCALE,
                        int(m.group(3)) / SCALE,
                        w_pt,
                        h_pt,
                    )
                    break
        if drawn_ms is None and crop_center(q, f"poll_{app_name.replace(' ', '_')}") != before_img:
            drawn_ms = (time.monotonic() - t0) * 1000.0
        if drawn_ms is not None and (not expect_new_win or win_bounds is not None):
            break
        time.sleep(0.04)
    if drawn_ms is None:
        drawn_ms = (time.monotonic() - t0) * 1000.0
    launch_lines.append(f'P1-LIVE-67 LAUNCH app="{app_name}" ms={drawn_ms:.1f}')
    print(f'LAUNCH app="{app_name}" ms={drawn_ms:.1f} bounds={win_bounds}', flush=True)
    time.sleep(0.8)
    return win_bounds


# Measure the 3 required app launches (System Settings, Filer, Alacritty).
settings_win = measure_launch("System Settings", DOCK_SETTINGS, expect_new_win=True)
filer_win = measure_launch("Filer", DOCK_FILER, expect_new_win=True)
alacritty_win = measure_launch("Alacritty", DOCK_ALACRITTY, expect_new_win=False)


def focus_alacritty():
    global pos
    q.press_esc()
    time.sleep(0.08)
    pos = click_at(q, pos, DOCK_ALACRITTY, DOCK_Y)
    time.sleep(0.45)
    pos = click_at(q, pos, 640, 400)
    time.sleep(0.25)


def trigger_perf_reset(scenario: str) -> None:
    for _ in range(3):
        focus_alacritty()
        n0 = len(read_serial())
        q.type_text(f"\necho {scenario}>/tmp/.eden_perf_reset\n")
        if wait_serial(rf"NEON-CA perf-reset scenario={re.escape(scenario)}\b", n0, 12.0):
            time.sleep(0.2)
            return
    raise RuntimeError(f"SkyLightServer did not acknowledge perf-reset for scenario={scenario}")


# Always use System Settings' real window bounds; fail clearly if unreadable.
if settings_win is None:
    raise RuntimeError(
        "window_drag: could not read System Settings window bounds from serial log "
        "(expected '30263 create wid=... bounds=...' with logical size >= 200x200)"
    )
_, sx, sy, sw, sh = settings_win
drag_x, drag_y = sx + sw * 0.5, sy + 14.0
resize_x, resize_y = sx + sw - 4.0, sy + sh - 4.0

# 1. window_drag
trigger_perf_reset("window_drag")
pos = click_at(q, pos, DOCK_SETTINGS, DOCK_Y)
time.sleep(0.3)
pos = glide(q, pos, drag_x, drag_y, steps=6, dt=0.012)
q.button("left", True)
time.sleep(0.05)
for dx in list(range(0, 140, 7)) + list(range(140, -100, -7)) + list(range(-100, 1, 7)):
    q.move_abs(drag_x + dx, drag_y + (dx // 4))
    time.sleep(0.016)
q.button("left", False)
pos = (drag_x, drag_y)
time.sleep(0.3)

# 2. window_resize
trigger_perf_reset("window_resize")
pos = click_at(q, pos, DOCK_SETTINGS, DOCK_Y)
time.sleep(0.3)
pos = glide(q, pos, resize_x, resize_y, steps=6, dt=0.012)
q.button("left", True)
time.sleep(0.05)
for delta in list(range(0, 84, 6)) + list(range(84, -42, -6)) + list(range(-42, 1, 6)):
    q.move_abs(resize_x + delta, resize_y + delta // 2)
    time.sleep(0.016)
q.button("left", False)
pos = (resize_x, resize_y)
time.sleep(0.3)

# 3. dock_sweep
trigger_perf_reset("dock_sweep")
pos = glide(q, pos, 430, DOCK_Y, steps=6, dt=0.012)
for _ in range(2):
    for x in range(430, 821, 13):
        q.move_abs(x, DOCK_Y)
        time.sleep(0.016)
    for x in range(820, 429, -13):
        q.move_abs(x, DOCK_Y)
        time.sleep(0.016)
pos = glide(q, pos, *PARK, steps=4, dt=0.012)
time.sleep(0.3)

# 4. menu_open
trigger_perf_reset("menu_open")
menu_xs = (14, 68, 124, 178)
for _ in range(2):
    for mx in menu_xs:
        pos = click_at(q, pos, mx, 13)
        time.sleep(0.12)
        for my in (48, 84, 120, 156):
            pos = glide(q, pos, mx + 24, my, steps=3, dt=0.014)
        q.press_esc()
        time.sleep(0.12)
pos = glide(q, pos, *PARK, steps=4, dt=0.012)
time.sleep(0.3)

# 5. scrolling (continuous Alacritty scrollback output + wheel events)
trigger_perf_reset("scrolling")
focus_alacritty()
q.type_text("i=1; while [ $i -le 120 ]; do echo \"P1-LIVE-67 scroll line $i\"; i=$((i+1)); done\n")
time.sleep(0.8)
for _ in range(18):
    q.send_events([{"type": "btn", "data": {"button": "wheel-up", "down": True}},
                   {"type": "btn", "data": {"button": "wheel-up", "down": False}}])
    time.sleep(0.025)
for _ in range(18):
    q.send_events([{"type": "btn", "data": {"button": "wheel-down", "down": True}},
                   {"type": "btn", "data": {"button": "wheel-down", "down": False}}])
    time.sleep(0.025)
time.sleep(0.4)

# 6. appkit_dirty_rect (AppKit 800x600 window redrawing a 64x64 pt area at 60 Hz)
focus_alacritty()
n_ak = len(read_serial())
q.type_text(
    "\n /usr/local/bin/p1_live67_appkit_dirty >/dev/console 2>&1 & "
    "P=$!; sleep 0.3; echo appkit_dirty_rect >/tmp/.eden_perf_reset; wait $P\n"
)
if not wait_serial(r"NEON-CA perf-reset scenario=appkit_dirty_rect\b", n_ak, 20.0):
    raise RuntimeError("SkyLightServer did not acknowledge perf-reset for appkit_dirty_rect")
if not wait_serial(r"P1_LIVE67_APPKIT_DONE", n_ak, 25.0):
    raise RuntimeError("appkit_dirty_rect helper did not complete")
time.sleep(0.2)

# Flush final scenario stats.
trigger_perf_reset("end")
q.close()

combined = read_serial() + "\n" + "\n".join(launch_lines) + "\n"
run_log_path.write_text(combined, encoding="utf-8")
print("DRIVER: PASS", flush=True)
PY

    kill "$QPID" 2>/dev/null || true
    wait "$QPID" 2>/dev/null || true
    QPID=""

    if [ ! -f "$SER" ] || [ "$drive_rc" -ne 0 ]; then
        echo "--- qemu-$r.log ---" >&2
        tail -n 40 "$T/qemu-$r.log" >&2 || true
        echo "--- driver-$r.log ---" >&2
        tail -n 40 "$T/driver-$r.log" >&2 || true
    fi
    gate_assert_serial_clean "$SER"
    [ "$drive_rc" -eq 0 ] || gate_die "Run $r driver exited rc=$drive_rc (see $T/driver-$r.log)"

    gate_info "Run $r stage breakdown (NEON-CA perf lines):"
    grep -a "NEON-CA perf" "$SER" | tail -n 30 || true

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

gate_info "Evaluating median-of-$RUNS CPU frame-time budgets & app launch baselines"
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
