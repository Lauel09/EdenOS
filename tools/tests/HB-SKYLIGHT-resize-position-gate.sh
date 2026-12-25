#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-SKYLIGHT-resize-position-gate.sh -- P1-LIVE-83 live window-resize
# fixed-edge stability & no-top-left-jump regression gate (tier1, arm64 HVF).
#
# Usage:
#   sh tools/tests/HB-SKYLIGHT-resize-position-gate.sh --host-only
#   sh tools/tests/HB-SKYLIGHT-resize-position-gate.sh --self-test
#   sh tools/tests/HB-SKYLIGHT-resize-position-gate.sh --arch arm64 [--smp 4] [--duration 30]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

HOST_ONLY=0
ARCH_ARG="arm64"
SMP="${EDEN_PERF_SMP:-4}"
DURATION="${EDEN_RESIZE_DURATION:-30}"
OUT_DIR=""

while [ "$#" -gt 0 ]; do
    case "$1" in
        --self-test|--host-only)
            HOST_ONLY=1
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
        --smp)
            [ "$#" -ge 2 ] || gate_die "--smp requires a positive integer"
            SMP="$2"
            shift 2
            ;;
        --duration)
            [ "$#" -ge 2 ] || gate_die "--duration requires seconds"
            DURATION="$2"
            shift 2
            ;;
        --out-dir)
            [ "$#" -ge 2 ] || gate_die "--out-dir requires a directory"
            OUT_DIR="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [--host-only | --self-test | --arch arm64] [--smp 4] [--duration 30]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$HOST_ONLY" = 1 ]; then
    gate_init "SKYLIGHT-resize-position" --arch "$ARCH_ARG" --host-only
else
    [ "$ARCH_ARG" = "arm64" ] || gate_die "Live SKYLIGHT-resize-position gate runs on --arch arm64 only (use --host-only for host oracle)"
    gate_init "SKYLIGHT-resize-position" --arch "$ARCH_ARG"
fi

HOST_TEST_SRC="$GATE_ROOT/tools/tests/apitests/appkit/nswindow_resize_frame_test.m"
[ -f "$HOST_TEST_SRC" ] || gate_die "Missing host oracle source: $HOST_TEST_SRC"

T=$(mktemp -d /tmp/eden-skylight-resize-pos.XXXXXX)
SLOT=""
QPID=""
cleanup() {
    if [ -n "$QPID" ]; then
        kill "$QPID" 2>/dev/null || true
        wait "$QPID" 2>/dev/null || true
    fi
    [ -z "$SLOT" ] || rm -rf "${GATE_COORD:?}/bootslot.${SLOT:?}"
    rm -rf "${T:?}"
}
trap cleanup EXIT
trap 'exit 130' INT TERM HUP

# --- Step 1: macOS host oracle ---
gate_info "Running macOS host oracle (nswindow_resize_frame_test.m)"
HOST_BIN="$T/nswindow_resize_frame_test"
HOST_RC=0
clang -framework Cocoa -o "$HOST_BIN" "$HOST_TEST_SRC" > "$T/host-build.log" 2>&1 || HOST_RC=$?
if [ "$HOST_RC" -eq 0 ]; then
    "$HOST_BIN" > "$T/host-run.log" 2>&1 || HOST_RC=$?
fi
cat "$T/host-run.log" 2>/dev/null || cat "$T/host-build.log" 2>/dev/null || true

if [ "$HOST_RC" -ne 0 ]; then
    echo "CHECK host_oracle_resize_fixed_edge: FAIL rc=$HOST_RC"
    echo "SUMMARY: PASS=0 FAIL=1"
    echo "GATE-FAIL"
    exit 1
fi
echo "CHECK host_oracle_resize_fixed_edge: PASS"

if [ "$HOST_ONLY" = 1 ]; then
    echo "SUMMARY: PASS=1 FAIL=0"
    echo "GATE-OK"
    exit 0
fi

# --- Step 2: Live arm64 HVF 2x 2560x1600 real-pointer resize sampling ---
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
printf 'SKYLIGHT-resize-position %s %s\n' "$$" "$(date)" > "$GATE_COORD/bootslot.$SLOT/owner"

gate_info "Preparing arm64 2x disk image from current sysroot"
IMG_DIR="$T/img"
mkdir -p "$IMG_DIR"
sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
    --arch arm64 --autologin --headless --img-dir "$IMG_DIR" --prepare-img \
    --preset 2560x1600 --hidpi 2 --smp "$SMP" > "$T/prepare-img.log" 2>&1 \
    || { tail -n 30 "$T/prepare-img.log" >&2 || true; gate_die "Failed to prepare arm64 disk image"; }

SER="$T/serial.log"
QMP="$T/qmp"
SHOTS="$T/shots"
mkdir -p "$SHOTS"
mkfifo "${QMP}.in" "${QMP}.out"

if [ -z "$OUT_DIR" ]; then
    OUT_DIR="$GATE_BUILD/evidence/resize-position-frames"
fi
mkdir -p "$OUT_DIR"

gate_info "Booting arm64 HVF 2x 2560x1600 (smp=$SMP) for ${DURATION}s real-pointer resize sampling"
sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
    --arch arm64 --autologin --headless --img-dir "$IMG_DIR" --reuse-img \
    --preset 2560x1600 --hidpi 2 --smp "$SMP" \
    --qmp "pipe:$QMP" --serial-log "$SER" > "$T/qemu.log" 2>&1 </dev/null &
QPID=$!

drive_rc=0
timeout 360 python3 - "$GATE_ROOT" "$QMP" "$SER" "$SHOTS" "$OUT_DIR" "$DURATION" <<'PY' \
    > "$T/driver.log" 2>&1 || drive_rc=$?
import math
import os
import re
import shutil
import sys
import time
from pathlib import Path

gate_root = Path(sys.argv[1]).resolve()
qmp_sock = sys.argv[2]
serial_path = Path(sys.argv[3])
shots_dir = Path(sys.argv[4])
out_dir = Path(sys.argv[5])
duration_s = float(sys.argv[6])

sys.dont_write_bytecode = True
sys.path.insert(0, str(gate_root / "tools/tests/desktop-e2e"))
from qmp_driver import PANIC_PATTERNS, QMPDriver  # noqa: E402

SCALE = 2
W, H = 1280, 800
PW, PH = W * SCALE, H * SCALE
PARK = (1180.0, 400.0)
TITLEBAR_PX = 52
MENUBAR_PX = 56
DOCK_TOP_PX = 1420
GRID_STEP = 4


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


def glide(q: QMPDriver, pos, x: float, y: float, steps: int = 6, dt: float = 0.012):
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


def load_ppm_grid(path: Path):
    data = path.read_bytes()
    # Parse P6 header: P6\nW H\n255\n
    idx = 0
    tokens = []
    n = len(data)
    while len(tokens) < 4 and idx < n:
        while idx < n and data[idx] in b" \t\r\n":
            idx += 1
        if idx < n and data[idx] == ord("#"):
            while idx < n and data[idx] != ord("\n"):
                idx += 1
            continue
        start = idx
        while idx < n and data[idx] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    if tokens[0] != b"P6":
        raise RuntimeError(f"unexpected PPM header in {path}")
    w = int(tokens[1])
    h = int(tokens[2])
    pix_off = idx + 1
    row_bytes = w * 3
    y0 = MENUBAR_PX
    y1 = min(h, DOCK_TOP_PX)
    rows = []
    for y in range(y0, y1, GRID_STEP):
        off = pix_off + y * row_bytes
        row = data[off : off + row_bytes]
        # Subsample every GRID_STEP pixels (step = GRID_STEP * 3)
        r = row[0 :: GRID_STEP * 3]
        g = row[1 :: GRID_STEP * 3]
        b = row[2 :: GRID_STEP * 3]
        rows.append((y, r, g, b))
    return w, h, rows


def compute_window_bbox(ref_rows, cur_rows, cur_px: int, cur_py: int):
    gw = len(ref_rows[0][1])
    gh = len(ref_rows)
    col_counts = [0] * gw
    row_counts = [0] * gh
    # Exclude cursor box (+/- 48px around cursor)
    cx0 = max(0, (cur_px - 48) // GRID_STEP)
    cx1 = min(gw, (cur_px + 48) // GRID_STEP + 1)

    thresh = 36
    for ri in range(gh):
        y, rr, rg, rb = ref_rows[ri]
        _, cr, cg, cb = cur_rows[ri]
        in_cur_y = abs(y - cur_py) <= 48
        rcnt = 0
        for ci in range(gw):
            if in_cur_y and cx0 <= ci < cx1:
                continue
            dr = cr[ci] - rr[ci]
            if dr < 0:
                dr = -dr
            if dr > thresh:
                rcnt += 1
                col_counts[ci] += 1
                continue
            dg = cg[ci] - rg[ci]
            if dg < 0:
                dg = -dg
            if dg > thresh:
                rcnt += 1
                col_counts[ci] += 1
                continue
            db = cb[ci] - rb[ci]
            if db < 0:
                db = -db
            if db > thresh:
                rcnt += 1
                col_counts[ci] += 1
        row_counts[ri] = rcnt

    # Solid window body threshold: >= 18 grid cells (72 physical px)
    min_run = 18
    x0 = x1 = y0 = y1 = -1
    for ci, c in enumerate(col_counts):
        if c >= min_run:
            if x0 < 0:
                x0 = ci * GRID_STEP
            x1 = ci * GRID_STEP
    for ri, c in enumerate(row_counts):
        if c >= min_run:
            yy = ref_rows[ri][0]
            if y0 < 0:
                y0 = yy
            y1 = yy
    return x0, y0, x1, y1


q = QMPDriver.connect_pipe(qmp_sock)
pos = PARK

if not wait_serial(r"LOGINWINDOW: desktop session ready", 0, 90.0):
    raise RuntimeError("timed out waiting for LOGINWINDOW: desktop session ready")

# Wait for the auto-launched terminal window (>= 800x600) before focusing & typing into it.
m_term = None
t_term_end = time.monotonic() + 20.0
while time.monotonic() < t_term_end:
    txt_t = read_serial()
    check_panic(txt_t)
    for m in re.finditer(
        r"30263 create wid=(\d+) bounds=(\d+),(\d+),([1-9]\d{2,}),([1-9]\d{2,})",
        txt_t,
    ):
        if int(m.group(4)) >= 800 and int(m.group(5)) >= 600:
            m_term = m
    if m_term:
        break
    time.sleep(0.1)
time.sleep(1.5)

# Schedule Pulse launch from auto-launched terminal, then close terminal cleanly
# so ref_bg.ppm captures pure desktop wallpaper without any open window.
if m_term:
    twid = int(m_term.group(1))
    tw, th = int(m_term.group(4)), int(m_term.group(5))
    tx = (PW - tw) // 2
    ty = (PH - th) // 2
    click_x = (tx + tw * 0.5) / SCALE
    click_y = (ty + th * 0.5) / SCALE
else:
    twid = 0
    click_x, click_y = 640.0, 400.0

pos = click_at(q, pos, click_x, click_y)
time.sleep(0.35)
txt_before_cmd = read_serial()
q.type_text(
    "\n(trap '' HUP; sleep 5; /System/Applications/Pulse.app/Contents/MacOS/Pulse) </dev/null >/dev/null 2>&1 &\n"
)
time.sleep(0.4)

# Close auto-launched terminal window via its WM close button
if m_term:
    cx = (tx + 14 * SCALE) / SCALE
    cy = (ty - TITLEBAR_PX * 0.5) / SCALE
    n_close = len(read_serial())
    pos = click_at(q, pos, cx, cy)
    if not wait_serial(rf"W7SKY wm close wid={twid}\b", n_close, 5.0):
        raise RuntimeError(f"timed out waiting for W7SKY wm close wid={twid}")
    time.sleep(0.6)
pos = glide(q, pos, *PARK, steps=4, dt=0.01)
time.sleep(0.5)

# Capture clean desktop reference BEFORE Pulse opens
ref_bg_ppm = shots_dir / "ref_bg.ppm"
q.execute("screendump", {"filename": str(ref_bg_ppm)})
_, _, ref_rows = load_ppm_grid(ref_bg_ppm)
print(f"CAPTURED ref_bg={ref_bg_ppm}", flush=True)

# Wait for Pulse window creation
n0 = len(txt_before_cmd)
m_win = wait_serial(
    r"30263 create wid=(\d+) bounds=(\d+),(\d+),([1-9]\d{2,}),([1-9]\d{2,})",
    n0,
    25.0,
)
if not m_win:
    raise RuntimeError("timed out waiting for Pulse window creation")
target_wid = int(m_win.group(1))
win_x = int(m_win.group(2))
win_y = int(m_win.group(3))
win_w = int(m_win.group(4))
win_h = int(m_win.group(5))
print(
    f"PULSE wid={target_wid} initial_bounds=({win_x},{win_y},{win_w},{win_h})",
    flush=True,
)
time.sleep(2.0)

# If Pulse opened close to x=0, drag its titlebar right so fixed left edge >= 400px
if win_x < 400:
    drag_lx = (win_x + win_w * 0.5) / SCALE
    drag_ly = (win_y + 28.0) / SCALE
    n_dr = len(read_serial())
    pos = glide(q, pos, drag_lx, drag_ly, steps=6, dt=0.012)
    q.button("left", True)
    time.sleep(0.06)
    if wait_serial(rf"W7SKY wm drag-start wid={target_wid}\b", n_dr, 2.0):
        pos = glide(q, pos, drag_lx + 180.0, drag_ly + 40.0, steps=8, dt=0.015)
        q.button("left", False)
        time.sleep(0.4)
        m_de = wait_serial(
            rf"W7SKY wm drag-end wid={target_wid} origin=\((-?\d+),(-?\d+)\)",
            n_dr,
            3.0,
        )
        if m_de:
            win_x = int(m_de.group(1))
            win_y = int(m_de.group(2))
    else:
        q.button("left", False)
        time.sleep(0.2)

# Measure idle baseline bbox of Pulse before resize
pos = glide(q, pos, *PARK, steps=4, dt=0.01)
time.sleep(0.3)
base_ppm = shots_dir / "baseline.ppm"
q.execute("screendump", {"filename": str(base_ppm)})
_, _, base_rows = load_ppm_grid(base_ppm)
base_x0, base_y0, base_x1, base_y1 = compute_window_bbox(
    ref_rows, base_rows, int(PARK[0] * SCALE), int(PARK[1] * SCALE)
)
print(
    f"BASELINE bbox=({base_x0},{base_y0},{base_x1},{base_y1}) win=({win_x},{win_y},{win_w},{win_h})",
    flush=True,
)
if base_x0 < 0 or base_y0 < 0:
    raise RuntimeError("failed to detect Pulse window in baseline screenshot")
if abs(base_x0 - win_x) > 48 or abs(base_y0 - win_y) > 48:
    raise RuntimeError(
        f"baseline bbox ({base_x0},{base_y0}) does not match Pulse origin ({win_x},{win_y}); ref_bg contaminated"
    )

# Grab bottom-right resize corner of Pulse
br_started = None
br_lx = (win_x + win_w - 3) / SCALE
br_ly = (win_y + win_h - 3) / SCALE
for ox, oy in [(0, 0), (-3, -3), (2, 2), (-6, -6), (4, 4)]:
    cand_x = br_lx + ox
    cand_y = br_ly + oy
    n_rs = len(read_serial())
    pos = glide(q, pos, cand_x, cand_y, steps=6, dt=0.012)
    q.button("left", True)
    time.sleep(0.08)
    m_rs = wait_serial(
        rf"W7SKY wm resize-start wid={target_wid} part=(\d+) rect=\((-?\d+),(-?\d+),(\d+),(\d+)\)",
        n_rs,
        1.5,
    )
    if m_rs:
        br_started = m_rs
        br_lx, br_ly = cand_x, cand_y
        break
    q.button("left", False)
    time.sleep(0.1)

if not br_started:
    raise RuntimeError(f"failed to start bottom-right resize on Pulse wid={target_wid}")

rs_part = int(br_started.group(1))
rs_x = int(br_started.group(2))
rs_y = int(br_started.group(3))
rs_w = int(br_started.group(4))
rs_h = int(br_started.group(5))
print(
    f"RESIZE-START wid={target_wid} part={rs_part} rect=({rs_x},{rs_y},{rs_w},{rs_h}) ptr=({br_lx:.1f},{br_ly:.1f})",
    flush=True,
)

# Drive continuous real-pointer resize for ~duration_s seconds while sampling >= 10 Hz.
# Oscillate outward larger and inward smaller (including past minSize) to exercise
# every AppKit resize & clamp path.
t_start = time.monotonic()
t_end = t_start + duration_s
frame_idx = 0
bad_frames = 0
jump_frames = 0
max_dx = 0
max_dy = 0
min_x1 = base_x1
max_x1 = base_x1
saved_bad = 0
frame_ppm = shots_dir / "cur.ppm"

# Fixed-edge tolerance in 2x physical pixels (allow shadow/AA jitter, catch any real jump)
EDGE_TOL_PX = 40
JUMP_DROP_PX = 100

while True:
    now = time.monotonic()
    elapsed = now - t_start
    if elapsed >= duration_s:
        break

    # Smooth oscillation: expand +140pt, shrink -220pt (below minSize), repeat ~4s period
    phase = (elapsed / 4.0) * 2.0 * math.pi
    dx_pt = 120.0 * math.sin(phase) - 40.0
    dy_pt = 90.0 * math.cos(phase * 0.85) - 30.0
    tx = max(80.0, min(W - 24.0, br_lx + dx_pt))
    ty = max(80.0, min(H - 60.0, br_ly + dy_pt))
    q.move_abs(tx, ty)

    q.execute("screendump", {"filename": str(frame_ppm)})
    _, _, cur_rows = load_ppm_grid(frame_ppm)
    fx0, fy0, fx1, fy1 = compute_window_bbox(
        ref_rows, cur_rows, int(round(tx * SCALE)), int(round(ty * SCALE))
    )
    frame_idx += 1

    if fx0 < 0 or fy0 < 0:
        bad_frames += 1
        print(f"FRAME {frame_idx:03d} t={elapsed:.2f}s: MISSING_WINDOW", flush=True)
    else:
        if fx1 < min_x1:
            min_x1 = fx1
        if fx1 > max_x1:
            max_x1 = fx1
        dx_edge = abs(fx0 - base_x0)
        dy_edge = abs(fy0 - base_y0)
        if dx_edge > max_dx:
            max_dx = dx_edge
        if dy_edge > max_dy:
            max_dy = dy_edge
        is_jump = (fx0 < base_x0 - JUMP_DROP_PX) or (fy0 < base_y0 - JUMP_DROP_PX)
        is_bad = (dx_edge > EDGE_TOL_PX) or (dy_edge > EDGE_TOL_PX) or is_jump
        if is_jump:
            jump_frames += 1
        if is_bad:
            bad_frames += 1
            print(
                f"FRAME {frame_idx:03d} t={elapsed:.2f}s: DRIFT bbox=({fx0},{fy0},{fx1},{fy1}) "
                f"base=({base_x0},{base_y0}) dx={dx_edge} dy={dy_edge} jump={int(is_jump)}",
                flush=True,
            )
            if saved_bad < 3:
                saved_bad += 1
                shutil.copy2(frame_ppm, out_dir / f"bad_frame_{saved_bad:02d}.ppm")

    # Pace to ~12 Hz if QMP screendump is faster than 80ms
    step_dt = time.monotonic() - now
    if step_dt < 0.08:
        time.sleep(0.08 - step_dt)

actual_dur = time.monotonic() - t_start
q.button("left", False)
time.sleep(0.3)
q.close()

hz = frame_idx / actual_dur if actual_dur > 0 else 0.0
width_span = max_x1 - min_x1
print(
    f"METRICS samples={frame_idx} duration_s={actual_dur:.2f} hz={hz:.2f} "
    f"base=({base_x0},{base_y0}) max_dx={max_dx} max_dy={max_dy} "
    f"width_span={width_span} bad_frames={bad_frames} jump_frames={jump_frames}",
    flush=True,
)

# Emit gate checks
pass_cnt = 0
fail_cnt = 0

samples_ok = frame_idx >= 60 and hz >= 2.0
print(
    f"CHECK resize_samples_sufficient: {'PASS' if samples_ok else 'FAIL'} "
    f"samples={frame_idx} duration_s={actual_dur:.2f} hz={hz:.2f}",
    flush=True,
)
if samples_ok:
    pass_cnt += 1
else:
    fail_cnt += 1

resize_ok = width_span >= 80
print(
    f"CHECK resize_actually_resized: {'PASS' if resize_ok else 'FAIL'} "
    f"width_span={width_span}",
    flush=True,
)
if resize_ok:
    pass_cnt += 1
else:
    fail_cnt += 1

edge_ok = bad_frames == 0
print(
    f"CHECK resize_fixed_edge_stable: {'PASS' if edge_ok else 'FAIL'} "
    f"max_dx={max_dx} max_dy={max_dy} bad_frames={bad_frames}/{frame_idx}",
    flush=True,
)
if edge_ok:
    pass_cnt += 1
else:
    fail_cnt += 1

jump_ok = jump_frames == 0
print(
    f"CHECK resize_no_topleft_jump: {'PASS' if jump_ok else 'FAIL'} "
    f"jump_frames={jump_frames}/{frame_idx}",
    flush=True,
)
if jump_ok:
    pass_cnt += 1
else:
    fail_cnt += 1

print(f"SUMMARY: PASS={pass_cnt} FAIL={fail_cnt}", flush=True)
sys.exit(0 if fail_cnt == 0 else 1)
PY

kill "$QPID" 2>/dev/null || true
wait "$QPID" 2>/dev/null || true
QPID=""

cat "$T/driver.log" || true

if [ ! -f "$SER" ]; then
    echo "--- qemu.log ---" >&2
    tail -n 40 "$T/qemu.log" >&2 || true
    echo "GATE-FAIL"
    exit 1
fi
gate_assert_serial_clean "$SER"

if [ "$drive_rc" -ne 0 ]; then
    echo "--- serial tail ---" >&2
    tail -n 40 "$SER" >&2 || true
    echo "GATE-FAIL"
    exit 1
fi

echo "GATE-OK"
exit 0
