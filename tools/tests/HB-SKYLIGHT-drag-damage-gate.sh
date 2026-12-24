#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-SKYLIGHT-drag-damage-gate.sh -- SkyLightServer window-drag damage &
# frame-time regression gate (tier1).
#
# Usage:
#   sh tools/tests/HB-SKYLIGHT-drag-damage-gate.sh --self-test
#   sh tools/tests/HB-SKYLIGHT-drag-damage-gate.sh --host-only
#   sh tools/tests/HB-SKYLIGHT-drag-damage-gate.sh --arch arm64 [--smp 4]
#
# Environment:
#   EDEN_GUI_BREAK=drag_damage    Inject stale uncovered pixels; gate must FAIL.
#   EDEN_GUI_BREAK=frame_budget   Inject slow frame times; gate must FAIL.
#   EDEN_PERF_SIMULATE_BUSY=1     Force busy-host guard; gate exits 2 (NOT MEASURED).

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
ARCH_ARG="arm64"
SMP="${EDEN_PERF_SMP:-4}"
JSON_OUT=""
MAX_LOAD=""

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
        --smp)
            [ "$#" -ge 2 ] || gate_die "--smp requires a positive integer"
            SMP="$2"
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
        -h|--help)
            echo "Usage: $0 [--self-test | --host-only | --arch arm64] [--smp 4] [--json-out PATH] [--max-load N]"
            exit 0
            ;;
        *)
            gate_die "Unknown argument: $1"
            ;;
    esac
done

if [ "$SELF_TEST" = 1 ]; then
    gate_init "SKYLIGHT-drag-damage" --arch "$ARCH_ARG" --host-only
else
    [ "$ARCH_ARG" = "arm64" ] || gate_die "Live SKYLIGHT-drag-damage gate runs on --arch arm64 only (use --self-test for host unit suite)"
    gate_init "SKYLIGHT-drag-damage" --arch "$ARCH_ARG"
fi

PROBE="$GATE_ROOT/tools/tests/desktop-e2e/cpu_perf_probe.py"
[ -f "$PROBE" ] || gate_die "Missing probe: $PROBE"

if [ -z "$JSON_OUT" ]; then
    if [ "$SELF_TEST" = 1 ]; then
        JSON_OUT="$GATE_OUT/skylight-drag-damage-selftest.json"
    else
        JSON_OUT="$GATE_BUILD/evidence/skylight-drag-damage-${ARCH_ARG}.json"
    fi
fi

if [ "$SELF_TEST" = 1 ]; then
    gate_info "Running host-only SKYLIGHT-drag-damage self-test (no VM)"
    python3 -m py_compile "$PROBE"
    echo "CHECK drag-damage-py-compile: PASS"
    python3 "$PROBE" --drag-damage-self-test --smp "$SMP" --json-out "$JSON_OUT"
    gate_info "PASS (host-only self-test; JSON: $JSON_OUT)"
    exit 0
fi

# --- Live arm64 2x HVF window-drag damage & frame-time gate ---
MAX_LOAD_ARGS=""
if [ -n "$MAX_LOAD" ]; then
    MAX_LOAD_ARGS="--max-load $MAX_LOAD"
fi
gate_info "Checking host load before booting arm64 HVF run (smp=$SMP)"
busy_rc=0
# shellcheck disable=SC2086
python3 "$PROBE" --check-host-busy --smp "$SMP" $MAX_LOAD_ARGS || busy_rc=$?
if [ "$busy_rc" -eq 2 ]; then
    echo "CHECK drag-damage-verdict: NOT MEASURED reason=busy_host smp=$SMP"
    gate_info "Host is busy — reporting NOT MEASURED (exit 2, never PASS)"
    exit 2
elif [ "$busy_rc" -ne 0 ]; then
    gate_die "Host load check failed unexpectedly (rc=$busy_rc)"
fi

T=$(mktemp -d /tmp/eden-skylight-drag-damage.XXXXXX)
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
printf 'SKYLIGHT-drag-damage %s %s\n' "$$" "$(date)" > "$GATE_COORD/bootslot.$SLOT/owner"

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
MANIFEST="$T/manifest.json"
mkdir -p "$SHOTS"
mkfifo "${QMP}.in" "${QMP}.out"

gate_info "Booting arm64 HVF 2x 2560x1600 (smp=$SMP) for drag_damage capture"
sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
    --arch arm64 --autologin --headless --img-dir "$IMG_DIR" --reuse-img \
    --preset 2560x1600 --hidpi 2 --smp "$SMP" \
    --qmp "pipe:$QMP" --serial-log "$SER" > "$T/qemu.log" 2>&1 </dev/null &
QPID=$!

drive_rc=0
timeout 360 python3 - "$GATE_ROOT" "$QMP" "$SER" "$SHOTS" "$MANIFEST" <<'PY' \
    > "$T/driver.log" 2>&1 || drive_rc=$?
import json
import re
import sys
import time
from pathlib import Path

gate_root = Path(sys.argv[1]).resolve()
qmp_sock = sys.argv[2]
serial_path = Path(sys.argv[3])
shots_dir = Path(sys.argv[4])
manifest_path = Path(sys.argv[5])

sys.dont_write_bytecode = True
sys.path.insert(0, str(gate_root / "tools/tests/desktop-e2e"))
from qmp_driver import PANIC_PATTERNS, QMPDriver  # noqa: E402

SCALE = 2
W, H = 1280, 800
PW, PH = W * SCALE, H * SCALE
DOCK_Y = 756
DOCK_TERM_X = 488
DOCK_TARGET_X = 604
PARK = (1180, 400)

# SkyLightServer 2x visual bounds margins (CARenderServerCore.c):
# titlebar=52px, shadow margins L=96, R=96, T=64, B=120, menubar=52px, dock top ~1420px.
TITLEBAR_PX = 52
SH_L, SH_R, SH_T, SH_B = 96, 96, 64, 120
MENUBAR_PX = 56
DOCK_TOP_PX = 1420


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


def visual_rect(ox: int, oy: int, ww: int, wh: int, titled: int):
    top_y = (oy - TITLEBAR_PX) if titled else oy
    return [ox - SH_L, top_y - SH_T, ox + ww + SH_R, oy + wh + SH_B]


def run_term_cmd(q: QMPDriver, cmd: str, wait_pat: str, close_after: bool = False) -> None:
    global pos
    pos = click_at(q, pos, 400, 400)
    time.sleep(0.25)
    n_start = len(read_serial())
    q.type_text(f"\n{cmd}\n")
    if wait_pat and not wait_serial(wait_pat, n_start, 15.0):
        raise RuntimeError(f"timed out waiting for {wait_pat}")
    if close_after:
        # Close the auto-launched terminal window via its WM close button so
        # ref_bg.ppm captures pure desktop wallpaper without a focused window.
        txt = read_serial()
        m_term = None
        for m in re.finditer(
            r"30263 create wid=(\d+) bounds=(\d+),(\d+),([1-9]\d{2,}),([1-9]\d{2,})", txt
        ):
            if int(m.group(4)) >= 800 and int(m.group(5)) >= 600:
                m_term = m
        if m_term:
            twid = int(m_term.group(1))
            tw, th = int(m_term.group(4)), int(m_term.group(5))
            tx = (PW - tw) // 2
            ty = (PH - th) // 2
            cx = (tx + 14 * SCALE) / SCALE
            cy = (ty - TITLEBAR_PX * 0.5) / SCALE
            n_close = len(txt)
            pos = click_at(q, pos, cx, cy)
            if not wait_serial(rf"W7SKY wm close wid={twid}\b", n_close, 5.0):
                raise RuntimeError(f"timed out waiting for W7SKY wm close wid={twid}")
            time.sleep(0.5)
        else:
            q.type_text("exit\n")
            time.sleep(1.0)


q = QMPDriver.connect_pipe(qmp_sock)
pos = PARK

if not wait_serial(r"LOGINWINDOW: desktop session ready", 0, 90.0):
    raise RuntimeError("timed out waiting for LOGINWINDOW: desktop session ready")
time.sleep(2.5)

# Schedule perf_reset for drag_damage from the auto-launched terminal, confirm
# terminal input works, then close terminal cleanly (ignoring HUP and closing
# PTY fds so Alacritty exits before ref_bg.ppm is captured).
run_term_cmd(
    q,
    "echo prep>/tmp/.eden_perf_reset; (trap '' HUP; sleep 9; echo drag_damage>/tmp/.eden_perf_reset) </dev/null >/dev/null 2>&1 &",
    r"NEON-CA perf-reset scenario=prep\b",
    close_after=True,
)
pos = glide(q, pos, *PARK, steps=4, dt=0.012)
time.sleep(0.5)

# Capture clean desktop reference full redraw BEFORE opening target window.
ref_bg_ppm = shots_dir / "ref_bg.ppm"
q.execute("screendump", {"filename": str(ref_bg_ppm)})
print(f"CAPTURED ref_bg={ref_bg_ppm}", flush=True)

# Launch the target desktop window from Dock and record its pixel bounds.
n0 = len(read_serial())
pos = click_at(q, pos, DOCK_TARGET_X, DOCK_Y)
pos = glide(q, pos, *PARK, steps=3, dt=0.01)
m_win = wait_serial(
    r"30263 create wid=(\d+) bounds=(\d+),(\d+),([1-9]\d{2,}),([1-9]\d{2,})",
    n0,
    20.0,
)
if not m_win:
    raise RuntimeError("timed out waiting for target window creation")
target_wid = int(m_win.group(1))
win_x = int(m_win.group(2))
win_y = int(m_win.group(3))
win_w = int(m_win.group(4))
win_h = int(m_win.group(5))
m_title = wait_serial(rf"W7SKY set_title wid={target_wid} titled=([01])", n0, 5.0)
titled = int(m_title.group(1)) if m_title else 0
print(f"TARGET wid={target_wid} titled={titled} bounds=({win_x},{win_y},{win_w},{win_h})", flush=True)
time.sleep(1.2)

# Position pointer on target window titlebar BEFORE drag_damage perf-reset so
# the perf window measures only drag frames (no Dock-click contamination).
drag_x = W * 0.5
drag_y = ((win_y - TITLEBAR_PX * 0.5) / SCALE) if titled else (win_y / SCALE + 32.0)
pos = glide(q, pos, drag_x, drag_y, steps=6, dt=0.012)

# Wait for the scheduled perf-reset so drag_damage measures only drag frames.
if not wait_serial(r"NEON-CA perf-reset scenario=drag_damage\b", n0, 20.0):
    raise RuntimeError("timed out waiting for scheduled NEON-CA perf-reset scenario=drag_damage")
time.sleep(0.2)

n_drag = len(read_serial())
q.button("left", True)
time.sleep(0.08)

m_ds = wait_serial(
    rf"W7SKY wm drag-start wid={target_wid} at \((\d+),(\d+)\) origin=\((-?\d+),(-?\d+)\)",
    n_drag,
    5.0,
)
if not m_ds:
    raise RuntimeError("did not observe W7SKY wm drag-start for target window")
start_px = int(m_ds.group(1))
start_py = int(m_ds.group(2))
orig_x = int(m_ds.group(3))
orig_y = int(m_ds.group(4))
print(f"DRAG-START wid={target_wid} ptr=({start_px},{start_py}) origin=({orig_x},{orig_y})", flush=True)

# 10 discrete drag steps (logical deltas from drag start) covering all 4 directions.
deltas_log = [
    (70, 0),
    (140, 15),
    (200, 35),
    (130, 40),
    (50, 30),
    (-30, 20),
    (-90, 5),
    (-40, -15),
    (45, 5),
    (120, 25),
]

steps_manifest = []
prev_ox, prev_oy = orig_x, orig_y
cur_lx, cur_ly = drag_x, drag_y

for idx, (dx_l, dy_l) in enumerate(deltas_log, start=1):
    target_lx = drag_x + dx_l
    target_ly = drag_y + dy_l
    t0 = time.monotonic()
    cur_lx, cur_ly = glide(q, (cur_lx, cur_ly), target_lx, target_ly, steps=4, dt=0.016)
    if idx == len(deltas_log):
        q.button("left", False)
    time.sleep(0.14)
    step_ms = round((time.monotonic() - t0) * 1000.0, 3)

    new_ox = orig_x + int(round((target_lx - drag_x) * SCALE))
    new_oy = orig_y + int(round((target_ly - drag_y) * SCALE))
    step_ppm = shots_dir / f"step_{idx:02d}.ppm"
    q.execute("screendump", {"filename": str(step_ppm)})

    old_vr = visual_rect(prev_ox, prev_oy, win_w, win_h, titled)
    new_vr = visual_rect(new_ox, new_oy, win_w, win_h, titled)
    cpx = int(round(target_lx * SCALE))
    cpy = int(round(target_ly * SCALE))
    steps_manifest.append(
        {
            "step": idx,
            "old_rect": old_vr,
            "new_rect": new_vr,
            "cursor_rect": [cpx - 24, cpy - 24, cpx + 72, cpy + 72],
            "ppm": str(step_ppm),
            "step_frame_ms": step_ms,
        }
    )
    print(f"STEP {idx:02d}: origin=({new_ox},{new_oy}) step_ms={step_ms}", flush=True)
    prev_ox, prev_oy = new_ox, new_oy

m_de = wait_serial(
    rf"W7SKY wm drag-end wid={target_wid} origin=\((-?\d+),(-?\d+)\)",
    n_drag,
    5.0,
)
if m_de:
    end_x, end_y = int(m_de.group(1)), int(m_de.group(2))
    print(f"DRAG-END wid={target_wid} actual_origin=({end_x},{end_y}) expected=({prev_ox},{prev_oy})", flush=True)

time.sleep(0.2)
q.close()

manifest = {
    "width": PW,
    "height": PH,
    "scale": SCALE,
    "reference_ppm": str(ref_bg_ppm),
    "serial_log": str(serial_path),
    "menubar_h": MENUBAR_PX,
    "dock_top": DOCK_TOP_PX,
    "aa_tolerance": 2,
    "min_steps": 8,
    "steps": steps_manifest,
}
manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
print("DRIVER: PASS", flush=True)
PY

kill "$QPID" 2>/dev/null || true
wait "$QPID" 2>/dev/null || true
QPID=""

if [ ! -f "$SER" ] || [ "$drive_rc" -ne 0 ]; then
    echo "--- qemu.log ---" >&2
    tail -n 40 "$T/qemu.log" >&2 || true
    echo "--- driver.log ---" >&2
    tail -n 40 "$T/driver.log" >&2 || true
fi
gate_assert_serial_clean "$SER"
[ "$drive_rc" -eq 0 ] || gate_die "drag_damage driver exited rc=$drive_rc"

gate_info "Driver log:"
cat "$T/driver.log"
gate_info "NEON-CA perf lines:"
grep -a "NEON-CA perf" "$SER" | tail -n 20 || true

gate_info "Evaluating drag_damage uncovered-region pixel parity & frame budgets"
eval_rc=0
# shellcheck disable=SC2086
python3 "$PROBE" --drag-damage-eval "$MANIFEST" --smp "$SMP" --json-out "$JSON_OUT" $MAX_LOAD_ARGS || eval_rc=$?
if [ "$eval_rc" -eq 2 ]; then
    gate_info "NOT MEASURED (busy host; exit 2, never PASS)"
    exit 2
elif [ "$eval_rc" -ne 0 ]; then
    gate_die "SKYLIGHT-drag-damage check FAILED (rc=$eval_rc; JSON: $JSON_OUT)"
fi

gate_info "PASS (JSON: $JSON_OUT)"
exit 0
