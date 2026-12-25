#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APPKIT-titlebar-corners-gate.sh
# Found by ticket APP-SUBLIME-TEXT-12.
# Tier1 gate for APPKIT-TITLEBAR-CORNERS (Sublime Text 4215 opaque black corner artifacts):
#   1. Host macOS reference run of the stock-SDK titled NSWindow probe (host decides correctness).
#   2. Headless arm64 HVF desktop run of the same probe via eden-desktop.sh + QMP screendump.
#   3. Evaluates top-left and top-right outer titlebar corner pixels against the clean wallpaper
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
HOST_OUT="$GATE_OUT/host.out"
HOST_ERR="$GATE_OUT/host.err"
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

gate_info "Running host macOS reference probe"
HOST_RC=0
"$HOST_BIN" --hold 0.3 >"$HOST_OUT" 2>"$HOST_ERR" || HOST_RC=$?
cat "$HOST_OUT"
if [ -s "$HOST_ERR" ]; then
    echo "--- HOST STDERR ---"
    cat "$HOST_ERR"
fi
[ "$HOST_RC" -eq 0 ] || gate_die "Host reference probe exited rc=$HOST_RC"
grep -q "^CHECK window_created PASS" "$HOST_OUT" || gate_die "Host probe failed window_created"
grep -q "^CHECK window_titled_not_borderless PASS" "$HOST_OUT" || gate_die "Host probe failed window_titled_not_borderless"
grep -q "^CHECK frame_matches_request PASS" "$HOST_OUT" || gate_die "Host probe failed frame_matches_request"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host probe reported non-zero FAILS"
grep -q "^APPKIT-TITLEBAR-CORNERS-PROBE-DONE$" "$HOST_OUT" || gate_die "Host probe missing DONE marker"
echo "CHECK host_reference_probe PASS"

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
OUTDIR="$GATE_OUT/arm64"
IMG_DIR="$OUTDIR/img"
PNG_DIR="$OUTDIR/pngs"
STAGE_ROOT="$OUTDIR/stage-sysroot"
QMP_PIPE="$OUTDIR/qmp"
PROBE_BIN="$OUTDIR/HB-APPKIT-titlebar-corners-probe"

rm -rf "$OUTDIR"
mkdir -p "$OUTDIR" "$IMG_DIR" "$PNG_DIR"

gate_info "[arm64] Cross-compiling stock-SDK corners probe"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation \
    "$PROBE_SRC" -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

LOCK_HELD=0
cleanup() {
    rm -rf "$STAGE_ROOT" "$QMP_PIPE.in" "$QMP_PIPE.out" 2>/dev/null || true
    if [ "$LOCK_HELD" -eq 1 ]; then
        gate_release_lock
        LOCK_HELD=0
    fi
}
trap cleanup EXIT INT TERM

gate_info "[arm64] Staging isolated desktop image with corners probe"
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
    --preset 1280x800 \
    --hidpi 1 \
    --no-audio \
    --img-dir "$IMG_DIR" \
    --prepare-img >"$OUTDIR/prepare-img.log" 2>&1 || {
        tail -n 30 "$OUTDIR/prepare-img.log" >&2
        gate_die "eden-desktop.sh --prepare-img failed"
    }

rm -rf "$STAGE_ROOT"
gate_release_lock
LOCK_HELD=0

mkfifo "$QMP_PIPE.in" "$QMP_PIPE.out"

gate_info "[arm64] Booting headless HVF desktop and capturing corner screenshots"
/usr/bin/python3 - "$GATE_ROOT" "$IMG_DIR" "$OUTDIR" "$PNG_DIR" "$QMP_PIPE" "$CORNER_RADIUS_PT" <<'PY'
import atexit
import math
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path

repo_root, img_dir, out_dir, png_dir, qmp_pipe, radius_s = sys.argv[1:7]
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
    "--preset", "1280x800",
    "--hidpi", "1",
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
    bmark = f"__C12_B_{seq}__"
    emark = f"__C12_E_{seq}__"
    start_pos = len(watcher.buf)
    payload = f"printf '\\n__C12_''B_{seq}__\\n'; {cmd}; printf '\\n__C12_''E_{seq}__\\n'"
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

def eval_corner(img_desk, img_win, x0, y0, w, h, r, is_right):
    r_int = int(math.ceil(r))
    total_outer = 0
    black_px = 0
    diff_sum = 0.0
    cx = (w - r) if is_right else r
    cy = r
    for dy in range(r_int):
        for dx_off in range(r_int):
            dx = (w - 1 - dx_off) if is_right else dx_off
            px = x0 + dx
            py = y0 + dy
            if px < 0 or py < 0 or px >= img_win.width or py >= img_win.height:
                continue
            # Strictly outside the rounded corner quarter-circle (same geometry as ca_rrect_cov_inline).
            dist_x = (dx + 0.5) - cx
            dist_y = (dy + 0.5) - cy
            if (is_right and dist_x <= 0.0) or ((not is_right) and dist_x >= 0.0) or dist_y >= 0.0:
                continue
            if math.hypot(dist_x, dist_y) <= (r + 0.5):
                continue
            total_outer += 1
            wr, wg, wb = img_desk.pixel(px, py)
            pr, pg, pb = img_win.pixel(px, py)
            diff_sum += (abs(pr - wr) + abs(pg - wg) + abs(pb - wb)) / 3.0
            if max(pr, pg, pb) <= 12 and max(wr, wg, wb) > 30:
                black_px += 1
    mean_diff = (diff_sum / total_outer) if total_outer > 0 else 999.0
    ok = (total_outer > 0) and (black_px == 0) and (mean_diff <= 28.0)
    return ok, black_px, total_outer, mean_diff

fails = 0
try:
    qmp = QMPDriver.connect_pipe(qmp_pipe, slow_mode=False)
    if not watcher.wait_for(r"login:", 120, lookback=8192):
        raise RuntimeError("timed out waiting for serial login:")
    watcher.send_command("root")
    if not watcher.wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30, lookback=8192):
        raise RuntimeError("timed out waiting for root shell prompt")
    watcher.send_command("exec /bin/sh")
    watcher.send_command("echo C12_SH_OK")
    if not watcher.wait_for(r"(?:^|\n)C12_SH_OK(?:\r?\n|$)", 20):
        raise RuntimeError("timed out switching to /bin/sh")

    run_guest("rm -f /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips /tmp/c12-probe.log", wait_s=15.0)
    dl = time.monotonic() + 45.0
    while time.monotonic() < dl:
        st = run_guest("test -f /tmp/systemuiserver.ready && test -f /tmp/dock.ready && echo DESK_READY || echo WAIT", wait_s=15.0)
        if "DESK_READY" in st:
            break
        watcher.pump(1.5)

    run_guest("killall -9 alacritty 2>/dev/null || true", wait_s=15.0)
    watcher.pump(0.8)

    _, img_desk = qmp.screendump(png_p / "01-desktop.png", as_png=True)
    write_checkpoint(img_desk, png_p / "01-desktop.png", meta={"step": "desktop"})

    out_pid = run_guest(
        "HOME=/var/root /usr/local/bin/HB-APPKIT-titlebar-corners-probe --hold 14 >/tmp/c12-probe.log 2>&1 </dev/null & echo LAUNCH_PID=$!",
        wait_s=15.0,
    )
    m_pid = re.search(r"LAUNCH_PID=(\d+)", out_pid)
    pid = int(m_pid.group(1)) if m_pid else 0

    probe_ready = False
    probe_log = ""
    ready_dl = time.monotonic() + 12.0
    while time.monotonic() < ready_dl:
        watcher.pump(1.0)
        probe_log = run_guest("cat /tmp/c12-probe.log 2>/dev/null || true", wait_s=15.0)
        if "PROBE_READY" in probe_log:
            probe_ready = True
            break
        if pid > 0:
            al = run_guest(f"kill -0 {pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", wait_s=15.0)
            if "ALIVE=0" in al:
                break

    watcher.pump(0.8)
    _, img_probe = qmp.screendump(png_p / "02-probe.png", as_png=True)
    write_checkpoint(img_probe, png_p / "02-probe.png", meta={"step": "probe"})

    if pid > 0:
        run_guest(f"kill -TERM {pid} 2>/dev/null || true", wait_s=10.0)
        watcher.pump(0.5)
    probe_log = run_guest("cat /tmp/c12-probe.log 2>/dev/null || true", wait_s=15.0)
    (out_p / "probe.log").write_text(probe_log + "\n", encoding="utf-8")

    for ln in probe_log.splitlines():
        print(f"  [guest:probe] {ln}", flush=True)

    crashes_out = run_guest(
        "c=0; for f in /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips; do "
        '[ -f "$f" ] && c=$((c+1)); done; echo GUEST_CRASH_COUNT=$c',
        wait_s=15.0,
    )
    m_cr = re.search(r"GUEST_CRASH_COUNT=(\d+)", crashes_out)
    guest_crashes = int(m_cr.group(1)) if m_cr else -1
    panics, serial_crashes = watcher.check_panics_and_crashes()

    full_diff = img_desk.diff_ratio(img_probe, step=2)["diff_ratio"]
    m_fr = re.search(r"PROBE_FRAME x=(-?\d+) y=(-?\d+) w=(\d+) h=(\d+) screen_w=(\d+) screen_h=(\d+)", probe_log)
    if m_fr:
        fx, fy, fw, fh, sw, sh = (int(v) for v in m_fr.groups())
        # Convert AppKit bottom-left origin to framebuffer top-left origin.
        wx = fx
        wy = sh - (fy + fh)
    else:
        wx, wy, fw, fh = 200, 240, 400, 300

    bbox = (max(0, wx), max(0, wy), min(img_probe.width, wx + fw), min(img_probe.height, wy + fh))
    win_diff = img_desk.diff_ratio(img_probe, bbox=bbox, step=2)["diff_ratio"]
    probe_checks_ok = (
        probe_ready
        and "CHECK window_created PASS" in probe_log
        and "CHECK window_titled_not_borderless PASS" in probe_log
        and "CHECK frame_matches_request PASS" in probe_log
    )
    window_visible = probe_checks_ok and (win_diff > 0.05)

    if not window_visible:
        print(
            f"CHECK probe_window_created FAIL (ready={probe_ready} win_diff={win_diff:.4f} "
            f"full_diff={full_diff:.4f} crashes={guest_crashes})",
            flush=True,
        )
        print("CHECK corner_tl_transparent FAIL (reason=window_not_visible)", flush=True)
        print("CHECK corner_tr_transparent FAIL (reason=window_not_visible)", flush=True)
        fails += 3
    else:
        print(
            f"CHECK probe_window_created PASS (frame={wx},{wy},{fw}x{fh} win_diff={win_diff:.4f} crashes={guest_crashes})",
            flush=True,
        )
        tl_ok, tl_blk, tl_tot, tl_md = eval_corner(img_desk, img_probe, wx, wy, fw, fh, radius_pt, is_right=False)
        tr_ok, tr_blk, tr_tot, tr_md = eval_corner(img_desk, img_probe, wx, wy, fw, fh, radius_pt, is_right=True)
        print(
            f"CHECK corner_tl_transparent {'PASS' if tl_ok else 'FAIL'} "
            f"(black_px={tl_blk}/{tl_tot} mean_diff={tl_md:.1f} radius_pt={radius_pt:g})",
            flush=True,
        )
        print(
            f"CHECK corner_tr_transparent {'PASS' if tr_ok else 'FAIL'} "
            f"(black_px={tr_blk}/{tr_tot} mean_diff={tr_md:.1f} radius_pt={radius_pt:g})",
            flush=True,
        )
        if not tl_ok:
            fails += 1
        if not tr_ok:
            fails += 1

    if panics or serial_crashes or guest_crashes != 0:
        print(
            f"CHECK guest_stability FAIL (panics={len(panics)} serial_crashes={len(serial_crashes)} guest_crashes={guest_crashes})",
            flush=True,
        )
        fails += 1
    else:
        print("CHECK guest_stability PASS (panics=0 crashes=0)", flush=True)

    watcher.send_command("sync; halt -q")
    watcher.pump(1.2)
finally:
    terminate_qemu(proc, qmp)
    watcher.close()
    qemu_err.close()

print(f"FAILS={fails}", flush=True)
sys.exit(0 if fails == 0 else 1)
PY
gate_assert_serial_clean "$OUTDIR/serial.log"
gate_info "ALL PASS (arch=arm64)"
