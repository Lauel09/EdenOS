#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APPKIT-titlebar-corners-gate.sh
# Found by ticket P2-LIVE-84 (and APP-SUBLIME-TEXT-12).
# Tier1 gate for APPKIT-TITLEBAR-CORNERS:
#   1. Host macOS reference run of the stock-SDK probe across normal, status-panel
#      (level >= 20), and full-display (frame == screen frame) modes.
#   2. Headless arm64 HVF desktop runs at both 1x (1280x800) and 2x (2560x1600)
#      via eden-desktop.sh + QMP screendump.
#   3. Evaluates:
#      - normal titled NSWindow: outer top corners show wallpaper/shadow, never titlebar
#        colour, brighter-than-wallpaper pixels or black; the rim/shadow band next to
#        the rounded arc is excluded from the mean difference used for transparency
#      - titled NSPanel at NSStatusWindowLevel (>= 20): square titlebar-colored corners (0 black px)
#      - full-display titled NSWindow: square titlebar-colored corners (0 black px)
#      using HM_CORNER_RADIUS_WINDOW_PT from include/eden/HarmonyMetrics.h (zero hardcoded radius).
#
# Usage:
#   sh tools/tests/HB-APPKIT-titlebar-corners-gate.sh [--arch arm64] [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APPKIT-TITLEBAR-CORNERS"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APPKIT-TITLEBAR-CORNERS" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/nswindow_titlebar_corners_test.m"
HARMONY_HDR="$GATE_ROOT/include/eden/HarmonyMetrics.h"
HOST_BIN="$GATE_OUT/host_probe"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
[ -f "$HARMONY_HDR" ] || gate_die "Missing metrics header: $HARMONY_HDR"

CORNER_RADIUS_PT=$(awk '/^#define[[:space:]]+HM_CORNER_RADIUS_WINDOW_PT[[:space:]]+/ { print $3; exit }' "$HARMONY_HDR")
[ -n "$CORNER_RADIUS_PT" ] || gate_die "HM_CORNER_RADIUS_WINDOW_PT not found in $HARMONY_HDR"

gate_info "Using HM_CORNER_RADIUS_WINDOW_PT=$CORNER_RADIUS_PT from include/eden/HarmonyMetrics.h"

gate_info "Building host macOS reference probe"
xcrun clang -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -fobjc-exceptions -isysroot "$HOST_SDK" \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

for mode in normal status-panel full-display square-to-rounded; do
    HOST_OUT="$GATE_OUT/host-${mode}.out"
    HOST_ERR="$GATE_OUT/host-${mode}.err"
    gate_info "Running host macOS reference probe (mode=$mode)"
    HOST_RC=0
    "$HOST_BIN" --mode "$mode" --hold 0.3 >"$HOST_OUT" 2>"$HOST_ERR" || HOST_RC=$?
    cat "$HOST_OUT"
    if [ -s "$HOST_ERR" ]; then
        echo "--- HOST STDERR ($mode) ---"
        cat "$HOST_ERR"
    fi
    [ "$HOST_RC" -eq 0 ] || gate_die "Host reference probe ($mode) exited rc=$HOST_RC"
    grep -q "^CHECK window_created PASS" "$HOST_OUT" || gate_die "Host probe ($mode) failed window_created"
    grep -q "^CHECK window_titled_not_borderless PASS" "$HOST_OUT" || gate_die "Host probe ($mode) failed window_titled_not_borderless"
    grep -q "^CHECK frame_matches_request PASS" "$HOST_OUT" || gate_die "Host probe ($mode) failed frame_matches_request"
    if [ "$mode" = "status-panel" ]; then
        grep -q "^CHECK window_level_status PASS" "$HOST_OUT" || gate_die "Host probe (status-panel) failed window_level_status"
    fi
    if [ "$mode" = "square-to-rounded" ]; then
        grep -q "^CHECK transition_initial_level_status PASS" "$HOST_OUT" || gate_die "Host probe (square-to-rounded) failed transition_initial_level_status"
        grep -q "^CHECK transition_final_level_normal PASS" "$HOST_OUT" || gate_die "Host probe (square-to-rounded) failed transition_final_level_normal"
    fi
    grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host probe ($mode) reported non-zero FAILS"
    grep -q "^APPKIT-TITLEBAR-CORNERS-PROBE-DONE$" "$HOST_OUT" || gate_die "Host probe ($mode) missing DONE marker"
    echo "CHECK host_reference_${mode} PASS"
done

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

for _a in $GATE_ARCHES; do
    if [ "$_a" != "arm64" ]; then
        gate_die "arm64 HVF only: refusing to boot non-arm64 VM ($_a)"
    fi
done

gate_arch_vars "arm64"
if [ -n "${EDEN_SYSROOT_ARM64:-}" ]; then
    EDEN_SYSROOT="$EDEN_SYSROOT_ARM64"
fi
OUTDIR="$GATE_OUT/arm64"
PROBE_BIN="$OUTDIR/HB-APPKIT-titlebar-corners-probe"

rm -rf "$OUTDIR"
mkdir -p "$OUTDIR"

gate_info "[arm64] Cross-compiling stock-SDK corners probe"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

LOCK_HELD=0
STAGE_ROOT="$OUTDIR/stage-sysroot"
ACTIVE_QMP_PIPE=""
cleanup() {
    rm -rf "$STAGE_ROOT" 2>/dev/null || true
    if [ -n "$ACTIVE_QMP_PIPE" ]; then
        rm -f "$ACTIVE_QMP_PIPE.in" "$ACTIVE_QMP_PIPE.out" 2>/dev/null || true
    fi
    if [ "$LOCK_HELD" -eq 1 ]; then
        gate_release_lock
        LOCK_HELD=0
    fi
}
trap cleanup EXIT INT TERM

run_scale_pass() {
    PASS_TAG="$1"
    PASS_PRESET="$2"
    PASS_HIDPI="$3"
    PASS_DIR="$OUTDIR/$PASS_TAG"
    IMG_DIR="$PASS_DIR/img"
    PNG_DIR="$PASS_DIR/pngs"
    QMP_PIPE="$PASS_DIR/qmp"
    ACTIVE_QMP_PIPE="$QMP_PIPE"

    rm -rf "$PASS_DIR" "$STAGE_ROOT"
    mkdir -p "$PASS_DIR" "$IMG_DIR" "$PNG_DIR"

    gate_info "[arm64][$PASS_TAG] Staging isolated desktop image ($PASS_PRESET hidpi=$PASS_HIDPI)"
    gate_acquire_lock
    LOCK_HELD=1
    cp -cR "$EDEN_SYSROOT" "$STAGE_ROOT" 2>/dev/null || cp -R "$EDEN_SYSROOT" "$STAGE_ROOT"
    mkdir -p "$STAGE_ROOT/usr/local/bin"
    cp -f "$PROBE_BIN" "$STAGE_ROOT/usr/local/bin/HB-APPKIT-titlebar-corners-probe"
    chmod +x "$STAGE_ROOT/usr/local/bin/HB-APPKIT-titlebar-corners-probe"

    EDEN_SYSROOT_ARM64="$STAGE_ROOT" sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
        --arch arm64 \
        --autologin \
        --headless \
        --preset "$PASS_PRESET" \
        --hidpi "$PASS_HIDPI" \
        --no-audio \
        --img-dir "$IMG_DIR" \
        --prepare-img >"$PASS_DIR/prepare-img.log" 2>&1 || {
            tail -n 30 "$PASS_DIR/prepare-img.log" >&2
            gate_die "[$PASS_TAG] eden-desktop.sh --prepare-img failed"
        }

    rm -rf "$STAGE_ROOT"
    gate_release_lock
    LOCK_HELD=0

    mkfifo "$QMP_PIPE.in" "$QMP_PIPE.out"

    gate_info "[arm64][$PASS_TAG] Booting headless HVF desktop and capturing corner screenshots"
    PASS_RC=0
    /usr/bin/python3 - "$GATE_ROOT" "$IMG_DIR" "$PASS_DIR" "$PNG_DIR" "$QMP_PIPE" "$CORNER_RADIUS_PT" "$PASS_PRESET" "$PASS_HIDPI" "$PASS_TAG" <<'PY' || PASS_RC=$?
import atexit
import math
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path

repo_root, img_dir, out_dir, png_dir, qmp_pipe, radius_s, preset, hidpi_s, tag = sys.argv[1:10]
radius_pt = float(radius_s)
e2e_dir = Path(repo_root) / "tools" / "tests" / "desktop-e2e"
sys.path.insert(0, str(e2e_dir))

from png_verify import write_checkpoint  # noqa: E402
from qmp_driver import QMPDriver, SerialWatcher, terminate_qemu  # noqa: E402

out_p = Path(out_dir)
png_p = Path(png_dir)

qemu_cmd = [
    "/bin/sh",
    str(Path(repo_root) / "tools" / "qemu" / "eden-desktop.sh"),
    "--arch", "arm64",
    "--autologin",
    "--headless",
    "--preset", preset,
    "--hidpi", hidpi_s,
    "--no-audio",
    "--reuse-img",
    "--img-dir", img_dir,
    "--qmp", f"pipe:{qmp_pipe}",
]

qemu_err = open(out_p / "qemu.stderr", "wb")
for _s in (signal.SIGTERM, signal.SIGHUP):
    signal.signal(_s, lambda *_: sys.exit(143))

proc = subprocess.Popen(
    qemu_cmd,
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=qemu_err,
    bufsize=0,
    start_new_session=True,
)
atexit.register(lambda: proc.poll() is None and os.killpg(proc.pid, signal.SIGKILL))
watcher = SerialWatcher(proc, out_p / "serial.log")
qmp = None
seq = 0

def run_guest(cmd: str, wait_s: float = 25.0) -> str:
    global seq
    seq += 1
    bmark = f"__C84_B_{seq}__"
    emark = f"__C84_E_{seq}__"
    start_pos = len(watcher.buf)
    payload = f"printf '\\n__C84_''B_{seq}__\\n'; {cmd}; printf '\\n__C84_''E_{seq}__\\n'"
    raw = ("\n" + payload + "\n").encode("utf-8")
    for i in range(0, len(raw), 40):
        proc.stdin.write(raw[i : i + 40])
        proc.stdin.flush()
        watcher.pump(0.015)
    m = watcher.wait_for(re.escape(emark), wait_s, lookback=max(0, len(watcher.buf) - start_pos))
    if not m:
        return ""
    txt = watcher.text(start_pos)
    ei = txt.rfind(emark)
    bi = txt.rfind(bmark, 0, ei)
    if bi < 0 or ei <= bi:
        return ""
    return txt[bi + len(bmark) : ei].strip()

def eval_outer_corner_vs_wallpaper(img_desk, img_win, x0, y0, w, h, r_px, is_right,
                                   ref_rgb, scale_px):
    """Check pixels outside a rounded top corner.

    A 1px dark rim and soft Gaussian shadow now occupy the band next to the
    rounded arc, so the mean difference to the wallpaper is measured only on
    samples beyond that band (1.5 backing-scale pixels).  Every outer sample
    is still checked for a black corner, titlebar-coloured pixels, and pixels
    brighter than the wallpaper (a square corner exposes the titlebar there).
    """
    r_int = int(math.ceil(r_px))
    total_outer = 0
    field_outer = 0
    black_px = 0
    titlebar_px = 0
    brighter_px = 0
    diff_sum = 0.0
    rr, rg, rb = ref_rgb
    edge_band = 1.5 * max(1.0, scale_px)
    cx = (w - r_px) if is_right else r_px
    cy = r_px

    def luma(r, g, b):
        return 0.299 * r + 0.587 * g + 0.114 * b

    for dy in range(r_int):
        for dx_off in range(r_int):
            dx = (w - 1 - dx_off) if is_right else dx_off
            px = x0 + dx
            py = y0 + dy
            if px < 0 or py < 0 or px >= img_win.width or py >= img_win.height:
                continue
            dist_x = (dx + 0.5) - cx
            dist_y = (dy + 0.5) - cy
            if (is_right and dist_x <= 0.0) or ((not is_right) and dist_x >= 0.0) or dist_y >= 0.0:
                continue
            radius = math.hypot(dist_x, dist_y)
            if radius <= (r_px + 0.5):
                continue
            total_outer += 1
            wr, wg, wb = img_desk.pixel(px, py)
            pr, pg, pb = img_win.pixel(px, py)
            if max(pr, pg, pb) <= 12 and max(wr, wg, wb) > 30:
                black_px += 1
            if (abs(pr - rr) + abs(pg - rg) + abs(pb - rb)) / 3.0 <= 16.0:
                titlebar_px += 1
            if luma(pr, pg, pb) > luma(wr, wg, wb) + 4.0:
                brighter_px += 1
            if radius - r_px > edge_band:
                field_outer += 1
                diff_sum += (abs(pr - wr) + abs(pg - wg) + abs(pb - wb)) / 3.0
    mean_diff = (diff_sum / field_outer) if field_outer > 0 else 999.0
    ok = (
        (total_outer > 0)
        and (field_outer > 0)
        and (black_px == 0)
        and (titlebar_px == 0)
        and (brighter_px == 0)
        and (mean_diff <= 28.0)
    )
    return ok, black_px, titlebar_px, brighter_px, total_outer, field_outer, mean_diff


def titlebar_ref_rgb(img_win, wx, wy, ww, scale_px):
    ref_x = min(img_win.width - 1, max(0, wx + ww // 2))
    ref_y = min(img_win.height - 1, max(0, wy + max(2, int(round(4.0 * scale_px)))))
    return img_win.pixel(ref_x, ref_y)


class _SyntheticCornerImage:
    def __init__(self, width, height, pixel_fn):
        self.width, self.height = width, height
        self._pixel_fn = pixel_fn

    def pixel(self, x, y):
        return self._pixel_fn(x, y)


def selftest_outer_corner_evaluator():
    """Prove the corner check still rejects square and black corners."""
    wall_rgb = (66, 79, 105)
    title_rgb = (239, 236, 229)
    shadow_rgb = (55, 66, 90)
    x0, y0, w, h, r = 20, 20, 40, 40, 10
    desk_img = _SyntheticCornerImage(80, 80, lambda x, y: wall_rgb)

    def make_window(kind):
        def px(x, y):
            if not (x0 <= x < x0 + w and y0 <= y < y0 + h):
                return wall_rgb
            if kind == "square":
                return title_rgb
            if kind == "black":
                return (0, 0, 0)
            cx, cy = x0 + r, y0 + r
            if x >= cx or y >= cy or math.hypot(x + 0.5 - cx, y + 0.5 - cy) <= r:
                return title_rgb
            return shadow_rgb
        return _SyntheticCornerImage(80, 80, px)

    rounded = eval_outer_corner_vs_wallpaper(
        desk_img, make_window("rounded"), x0, y0, w, h, r, False, title_rgb, 1.0)
    square = eval_outer_corner_vs_wallpaper(
        desk_img, make_window("square"), x0, y0, w, h, r, False, title_rgb, 1.0)
    black = eval_outer_corner_vs_wallpaper(
        desk_img, make_window("black"), x0, y0, w, h, r, False, title_rgb, 1.0)
    ok = rounded[0] and (not square[0]) and (not black[0])
    detail = (f"rounded={'PASS' if rounded[0] else 'FAIL'} "
              f"square={'REJECTED' if not square[0] else 'ACCEPTED'} "
              f"square_titlebar_px={square[2]} square_brighter_px={square[3]} "
              f"black={'REJECTED' if not black[0] else 'ACCEPTED'} "
              f"black_px={black[1]}")
    return ok, detail

def eval_outer_corner_square_nonblack(img_win, x0, y0, w, h, r_px, is_right, ref_rgb):
    r_int = int(math.ceil(r_px))
    total_outer = 0
    black_px = 0
    diff_sum = 0.0
    rr, rg, rb = ref_rgb
    cx = (w - r_px) if is_right else r_px
    cy = r_px
    for dy in range(r_int):
        for dx_off in range(r_int):
            dx = (w - 1 - dx_off) if is_right else dx_off
            px = x0 + dx
            py = y0 + dy
            if px < 0 or py < 0 or px >= img_win.width or py >= img_win.height:
                continue
            dist_x = (dx + 0.5) - cx
            dist_y = (dy + 0.5) - cy
            if (is_right and dist_x <= 0.0) or ((not is_right) and dist_x >= 0.0) or dist_y >= 0.0:
                continue
            if math.hypot(dist_x, dist_y) <= (r_px + 0.5):
                continue
            total_outer += 1
            pr, pg, pb = img_win.pixel(px, py)
            diff_sum += (abs(pr - rr) + abs(pg - rg) + abs(pb - rb)) / 3.0
            if max(pr, pg, pb) <= 18:
                black_px += 1
    mean_diff = (diff_sum / total_outer) if total_outer > 0 else 999.0
    ok = (total_outer > 0) and (black_px == 0) and (mean_diff <= 28.0)
    return ok, black_px, total_outer, mean_diff

def launch_and_capture(mode, png_name):
    log_path = f"/tmp/c84-{mode}.log"
    run_guest(f"rm -f {log_path}", wait_s=10.0)
    out_pid = run_guest(
        f"HOME=/var/root /usr/local/bin/HB-APPKIT-titlebar-corners-probe --mode {mode} --check-backing --hold 14 >{log_path} 2>&1 </dev/null & echo LAUNCH_PID=$!",
        wait_s=15.0,
    )
    m_pid = re.search(r"LAUNCH_PID=(\d+)", out_pid)
    pid = int(m_pid.group(1)) if m_pid else 0

    probe_ready = False
    probe_log = ""
    ready_dl = time.monotonic() + 14.0
    while time.monotonic() < ready_dl:
        watcher.pump(1.0)
        probe_log = run_guest(f"cat {log_path} 2>/dev/null || true", wait_s=15.0)
        if "PROBE_READY" in probe_log:
            probe_ready = True
            break
        if pid > 0:
            al = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=15.0)
            if "ALIVE=0" in al:
                break

    watcher.pump(0.8)
    _, img_cap = qmp.screendump(png_p / png_name, as_png=True)
    write_checkpoint(img_cap, png_p / png_name, meta={"step": mode, "tag": tag})

    if pid > 0:
        run_guest(f"kill -TERM {pid} 2>/dev/null || true", wait_s=10.0)
        watcher.pump(0.6)
    probe_log = run_guest(f"cat {log_path} 2>/dev/null || true", wait_s=15.0)
    (out_p / f"probe-{mode}.log").write_text(probe_log + "\n", encoding="utf-8")
    for ln in probe_log.splitlines():
        print(f"  [{tag}:guest:{mode}] {ln}", flush=True)
    return probe_ready, probe_log, img_cap

def parse_frame_px(probe_log, img_cap):
    m_fr = re.search(
        r"PROBE_FRAME mode=\S+ x=(-?\d+) y=(-?\d+) w=(\d+) h=(\d+) screen_w=(\d+) screen_h=(\d+)",
        probe_log,
    )
    if m_fr:
        fx, fy, fw, fh, sw, sh = (int(v) for v in m_fr.groups())
        sx = (img_cap.width / float(sw)) if sw > 0 else 1.0
        sy = (img_cap.height / float(sh)) if sh > 0 else 1.0
        wx = int(round(fx * sx))
        wy = int(round((sh - (fy + fh)) * sy))
        ww = int(round(fw * sx))
        wh = int(round(fh * sy))
        return wx, wy, ww, wh, sx
    return 200, 240, 400, 300, 1.0

fails = 0
st_ok, st_detail = selftest_outer_corner_evaluator()
print(f"CHECK {tag}_corner_evaluator_selftest {'PASS' if st_ok else 'FAIL'} ({st_detail})", flush=True)
if not st_ok:
    fails += 1
try:
    qmp = QMPDriver.connect_pipe(qmp_pipe, slow_mode=False)
    if not watcher.wait_for(r"login:", 120, lookback=8192):
        raise RuntimeError("timed out waiting for serial login:")
    watcher.send_command("root")
    if not watcher.wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30, lookback=8192):
        raise RuntimeError("timed out waiting for root shell prompt")
    watcher.send_command("exec /bin/sh")
    watcher.send_command("echo C84_SH_OK")
    if not watcher.wait_for(r"(?:^|\n)C84_SH_OK(?:\r?\n|$)", 20):
        raise RuntimeError("timed out switching to /bin/sh")

    run_guest("rm -f /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/c84-*.log", wait_s=15.0)
    dl = time.monotonic() + 45.0
    while time.monotonic() < dl:
        st = run_guest("test -f /tmp/systemuiserver.ready && test -f /tmp/dock.ready && echo DESK_READY || echo WAIT", wait_s=15.0)
        if "DESK_READY" in st:
            break
        watcher.pump(1.5)

    run_guest("killall -9 alacritty 2>/dev/null || true", wait_s=15.0)
    watcher.pump(0.8)

    _, img_desk = qmp.screendump(png_p / "01-desktop.png", as_png=True)
    write_checkpoint(img_desk, png_p / "01-desktop.png", meta={"step": "desktop", "tag": tag})

    # --- Case 1: Normal titled NSWindow (rounded, transparent outer corners) ---
    ready, log, img_norm = launch_and_capture("normal", "02-normal.png")
    wx, wy, ww, wh, scale_px = parse_frame_px(log, img_norm)
    r_px = radius_pt * scale_px
    bbox = (max(0, wx), max(0, wy), min(img_norm.width, wx + ww), min(img_norm.height, wy + wh))
    win_diff = img_desk.diff_ratio(img_norm, bbox=bbox, step=2)["diff_ratio"]
    norm_vis = ready and ("CHECK window_created PASS" in log) and ("CHECK frame_matches_request PASS" in log) and (win_diff > 0.05)
    norm_backing = "CHECK backing_corners_transparent PASS" in log
    if not norm_vis:
        print(f"CHECK {tag}_normal_created FAIL (ready={ready} win_diff={win_diff:.4f})", flush=True)
        fails += 3
    else:
        print(f"CHECK {tag}_normal_created PASS (frame={wx},{wy},{ww}x{wh} scale={scale_px:.1f} win_diff={win_diff:.4f})", flush=True)
        norm_ref = titlebar_ref_rgb(img_norm, wx, wy, ww, scale_px)
        tl_ok, tl_blk, tl_title, tl_bright, tl_tot, tl_field, tl_md = eval_outer_corner_vs_wallpaper(
            img_desk, img_norm, wx, wy, ww, wh, r_px, False, norm_ref, scale_px)
        tr_ok, tr_blk, tr_title, tr_bright, tr_tot, tr_field, tr_md = eval_outer_corner_vs_wallpaper(
            img_desk, img_norm, wx, wy, ww, wh, r_px, True, norm_ref, scale_px)
        print(f"CHECK {tag}_normal_corner_tl_transparent {'PASS' if tl_ok else 'FAIL'} (black_px={tl_blk}/{tl_tot} titlebar_px={tl_title} brighter_px={tl_bright} checked={tl_field}/{tl_tot} mean_diff={tl_md:.1f} r_px={r_px:g})", flush=True)
        print(f"CHECK {tag}_normal_corner_tr_transparent {'PASS' if tr_ok else 'FAIL'} (black_px={tr_blk}/{tr_tot} titlebar_px={tr_title} brighter_px={tr_bright} checked={tr_field}/{tr_tot} mean_diff={tr_md:.1f} r_px={r_px:g})", flush=True)
        if not tl_ok:
            fails += 1
        if not tr_ok:
            fails += 1
    print(f"CHECK {tag}_normal_backing_transparent {'PASS' if norm_backing else 'FAIL'}", flush=True)
    if not norm_backing:
        fails += 1

    # --- Case 2: Titled NSPanel at NSStatusWindowLevel (>= 20, square titlebar-colored corners) ---
    ready, log, img_panel = launch_and_capture("status-panel", "03-status-panel.png")
    wx, wy, ww, wh, scale_px = parse_frame_px(log, img_panel)
    r_px = radius_pt * scale_px
    bbox = (max(0, wx), max(0, wy), min(img_panel.width, wx + ww), min(img_panel.height, wy + wh))
    win_diff = img_desk.diff_ratio(img_panel, bbox=bbox, step=2)["diff_ratio"]
    panel_vis = (
        ready
        and ("CHECK window_created PASS" in log)
        and ("CHECK window_level_status PASS" in log)
        and ("CHECK frame_matches_request PASS" in log)
        and (win_diff > 0.05)
    )
    panel_backing = "CHECK backing_corners_square_nonblack PASS" in log
    if not panel_vis:
        print(f"CHECK {tag}_status_panel_created FAIL (ready={ready} win_diff={win_diff:.4f})", flush=True)
        fails += 3
    else:
        print(f"CHECK {tag}_status_panel_created PASS (frame={wx},{wy},{ww}x{wh} scale={scale_px:.1f} win_diff={win_diff:.4f})", flush=True)
        ref_x = min(img_panel.width - 1, max(0, wx + ww // 2))
        ref_y = min(img_panel.height - 1, max(0, wy + max(2, int(round(4.0 * scale_px)))))
        ref_rgb = img_panel.pixel(ref_x, ref_y)
        tl_ok, tl_blk, tl_tot, tl_md = eval_outer_corner_square_nonblack(img_panel, wx, wy, ww, wh, r_px, False, ref_rgb)
        tr_ok, tr_blk, tr_tot, tr_md = eval_outer_corner_square_nonblack(img_panel, wx, wy, ww, wh, r_px, True, ref_rgb)
        print(f"CHECK {tag}_status_panel_corner_tl_square {'PASS' if tl_ok else 'FAIL'} (black_px={tl_blk}/{tl_tot} mean_diff={tl_md:.1f} ref={ref_rgb})", flush=True)
        print(f"CHECK {tag}_status_panel_corner_tr_square {'PASS' if tr_ok else 'FAIL'} (black_px={tr_blk}/{tr_tot} mean_diff={tr_md:.1f} ref={ref_rgb})", flush=True)
        if not tl_ok:
            fails += 1
        if not tr_ok:
            fails += 1
    print(f"CHECK {tag}_status_panel_backing_square {'PASS' if panel_backing else 'FAIL'}", flush=True)
    if not panel_backing:
        fails += 1

    # --- Case 3: Full-display titled NSWindow (frame == screen frame, square titlebar-colored corners) ---
    ready, log, img_full = launch_and_capture("full-display", "04-full-display.png")
    wx, wy, ww, wh, scale_px = parse_frame_px(log, img_full)
    r_px = radius_pt * scale_px
    full_diff = img_desk.diff_ratio(img_full, step=4)["diff_ratio"]
    full_vis = ready and ("CHECK window_created PASS" in log) and ("CHECK frame_matches_request PASS" in log) and (full_diff > 0.15)
    full_backing = "CHECK backing_corners_square_nonblack PASS" in log
    if not full_vis:
        print(f"CHECK {tag}_full_display_created FAIL (ready={ready} full_diff={full_diff:.4f})", flush=True)
        fails += 2
    else:
        print(f"CHECK {tag}_full_display_created PASS (frame={wx},{wy},{ww}x{wh} scale={scale_px:.1f} full_diff={full_diff:.4f})", flush=True)
        # Verify framebuffer top corners have zero black pixels (even under translucent menubar)
        tl_p = img_full.pixel(0, 0)
        tr_p = img_full.pixel(img_full.width - 1, 0)
        fb_nonblack = (max(tl_p) > 20) and (max(tr_p) > 20)
        print(f"CHECK {tag}_full_display_fb_corners_nonblack {'PASS' if fb_nonblack else 'FAIL'} (tl={tl_p} tr={tr_p})", flush=True)
        if not fb_nonblack:
            fails += 1
    print(f"CHECK {tag}_full_display_backing_square {'PASS' if full_backing else 'FAIL'}", flush=True)
    if not full_backing:
        fails += 1

    # --- Case 4: Live square->rounded transition in the SAME window ---
    ready, log, img_trans = launch_and_capture("square-to-rounded", "05-square-to-rounded.png")
    wx, wy, ww, wh, scale_px = parse_frame_px(log, img_trans)
    r_px = radius_pt * scale_px
    bbox = (max(0, wx), max(0, wy), min(img_trans.width, wx + ww), min(img_trans.height, wy + wh))
    win_diff = img_desk.diff_ratio(img_trans, bbox=bbox, step=2)["diff_ratio"]
    trans_vis = (
        ready
        and ("CHECK window_created PASS" in log)
        and ("CHECK transition_initial_level_status PASS" in log)
        and ("CHECK transition_final_level_normal PASS" in log)
        and ("CHECK frame_matches_request PASS" in log)
        and (win_diff > 0.05)
    )
    trans_before = "CHECK transition_before_square_nonblack PASS" in log
    trans_after = "CHECK transition_after_rounded_transparent PASS" in log
    if not trans_vis:
        print(f"CHECK {tag}_square_to_rounded_created FAIL (ready={ready} win_diff={win_diff:.4f})", flush=True)
        fails += 3
    else:
        print(f"CHECK {tag}_square_to_rounded_created PASS (frame={wx},{wy},{ww}x{wh} scale={scale_px:.1f} win_diff={win_diff:.4f})", flush=True)
        trans_ref = titlebar_ref_rgb(img_trans, wx, wy, ww, scale_px)
        tl_ok, tl_blk, tl_title, tl_bright, tl_tot, tl_field, tl_md = eval_outer_corner_vs_wallpaper(
            img_desk, img_trans, wx, wy, ww, wh, r_px, False, trans_ref, scale_px)
        tr_ok, tr_blk, tr_title, tr_bright, tr_tot, tr_field, tr_md = eval_outer_corner_vs_wallpaper(
            img_desk, img_trans, wx, wy, ww, wh, r_px, True, trans_ref, scale_px)
        print(f"CHECK {tag}_square_to_rounded_corner_tl_transparent {'PASS' if tl_ok else 'FAIL'} (black_px={tl_blk}/{tl_tot} titlebar_px={tl_title} brighter_px={tl_bright} checked={tl_field}/{tl_tot} mean_diff={tl_md:.1f} r_px={r_px:g})", flush=True)
        print(f"CHECK {tag}_square_to_rounded_corner_tr_transparent {'PASS' if tr_ok else 'FAIL'} (black_px={tr_blk}/{tr_tot} titlebar_px={tr_title} brighter_px={tr_bright} checked={tr_field}/{tr_tot} mean_diff={tr_md:.1f} r_px={r_px:g})", flush=True)
        if not tl_ok:
            fails += 1
        if not tr_ok:
            fails += 1
    print(f"CHECK {tag}_square_to_rounded_backing_before_square {'PASS' if trans_before else 'FAIL'}", flush=True)
    if not trans_before:
        fails += 1
    print(f"CHECK {tag}_square_to_rounded_backing_after_transparent {'PASS' if trans_after else 'FAIL'}", flush=True)
    if not trans_after:
        fails += 1

    crashes_out = run_guest(
        "c=0; for f in /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips; do "
        '[ -f "$f" ] && c=$((c+1)); done; echo GUEST_CRASH_COUNT=$c',
        wait_s=15.0,
    )
    m_cr = re.search(r"GUEST_CRASH_COUNT=(\d+)", crashes_out)
    guest_crashes = int(m_cr.group(1)) if m_cr else -1
    panics, serial_crashes = watcher.check_panics_and_crashes()
    if panics or serial_crashes or guest_crashes != 0:
        print(f"CHECK {tag}_guest_stability FAIL (panics={len(panics)} serial_crashes={len(serial_crashes)} guest_crashes={guest_crashes})", flush=True)
        fails += 1
    else:
        print(f"CHECK {tag}_guest_stability PASS (panics=0 crashes=0)", flush=True)

    watcher.send_command("sync; halt -q")
    watcher.pump(1.2)
finally:
    terminate_qemu(proc, qmp)
    watcher.close()
    qemu_err.close()

print(f"PASS_TAG={tag} FAILS={fails}", flush=True)
sys.exit(0 if fails == 0 else 1)
PY
    rm -f "$QMP_PIPE.in" "$QMP_PIPE.out" 2>/dev/null || true
    ACTIVE_QMP_PIPE=""
    gate_assert_serial_clean "$PASS_DIR/serial.log"
    return "$PASS_RC"
}

TOTAL_FAILS=0
if ! run_scale_pass "1x" "1280x800" "1"; then
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi
if ! run_scale_pass "2x" "2560x1600" "2"; then
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

if [ "$TOTAL_FAILS" -ne 0 ]; then
    gate_die "APPKIT-TITLEBAR-CORNERS failed ($TOTAL_FAILS scale pass(es) failed)"
fi

gate_info "ALL PASS (arch=arm64 1x+2x)"
