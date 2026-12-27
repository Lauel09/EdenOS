#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-APP-calayer-display-gate.sh
# CALayer on-screen display gate: small-view redraw parity, colour stability
# and two-frame display (red, then green).
#
# A small opaque layer-backed view inside a layer-backed content view changes
# its drawn contents and must redraw only that view; the host macOS run is the
# ground truth.  A non-opaque layer-backed view over an opaque white view must
# keep its on-screen 50%-red colour stable across six redraws.  A layer-backed
# NSWindow then requests two frames solely via -[CALayer setNeedsDisplayInRect:],
# and the host QMP driver samples the real framebuffer requiring red first,
# then green.
#
# Usage:
#   sh tools/tests/HB-APP-calayer-display-gate.sh [--arch arm64|both] [--host-only]
#   EDEN_SYSROOT_ARM64=/path/to/sysroot sh tools/tests/HB-APP-calayer-display-gate.sh

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_OUT_ENV="${GATE_OUT:-}"
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-CALAYER-TWO-FRAME"
GATE_OUT="${GATE_OUT_ENV:-$GATE_OUT_DEFAULT}"
gate_init "APP-CALAYER-TWO-FRAME" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/quartzcore/app_calayer_two_frame_test.m"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

gate_info "Running host macOS small-view redraw reference"
HOST_BIN="$GATE_OUT/host-probe"
HOST_SMALL_OUT="$GATE_OUT/host-small-view.out"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework CoreGraphics -framework Foundation -framework QuartzCore \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" --small-view >"$HOST_SMALL_OUT" 2>"$GATE_OUT/host-small-view.err"
cat "$HOST_SMALL_OUT"
grep -q '^FAILS=0$' "$HOST_SMALL_OUT" || gate_die "Host small-view redraw probe reported FAILS"
grep -q '^HB-APP-CALAYER-SMALL-VIEW-DONE$' "$HOST_SMALL_OUT" || gate_die "Host small-view redraw probe missing DONE marker"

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
PROBE_BIN="$OUTDIR/HB-APP-calayer-two-frame-probe"
IMG_DIR="$OUTDIR/img"
PNG_DIR="$OUTDIR/pngs"
QMP_PIPE="$OUTDIR/qmp"
STAGE_ROOT="$OUTDIR/stage-sysroot"

rm -rf "$OUTDIR"
mkdir -p "$OUTDIR" "$IMG_DIR" "$PNG_DIR"

gate_info "[arm64] Verifying QuartzCore.framework binary hygiene"
gate_verify_bin arm64 "$EDEN_SYSROOT/System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"

gate_info "[arm64] Cross-compiling two-frame CALayer probe"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework CoreGraphics -framework Foundation -framework QuartzCore \
    "$PROBE_SRC" -o "$PROBE_BIN"
gate_verify_bin arm64 "$PROBE_BIN"

ACTIVE_PIPE=""
LOCK_HELD=0
cleanup() {
    rm -rf "$STAGE_ROOT" 2>/dev/null || true
    if [ -n "$ACTIVE_PIPE" ]; then
        rm -f "$ACTIVE_PIPE.in" "$ACTIVE_PIPE.out" 2>/dev/null || true
        ACTIVE_PIPE=""
    fi
    if [ "$LOCK_HELD" -eq 1 ]; then
        gate_release_lock
        LOCK_HELD=0
    fi
}
trap cleanup EXIT INT TERM

gate_info "[arm64] Staging isolated desktop image with two-frame probe"
gate_acquire_lock
LOCK_HELD=1
rm -rf "$STAGE_ROOT"
if ! cp -cR "$EDEN_SYSROOT" "$STAGE_ROOT" 2>/dev/null; then
    rm -rf "$STAGE_ROOT"
    mkdir -p "$STAGE_ROOT"
    cp -R "$EDEN_SYSROOT/." "$STAGE_ROOT/"
fi
mkdir -p "$STAGE_ROOT/usr/local/bin"
cp -f "$PROBE_BIN" "$STAGE_ROOT/usr/local/bin/HB-APP-calayer-two-frame-probe"
chmod +x "$STAGE_ROOT/usr/local/bin/HB-APP-calayer-two-frame-probe"

EDEN_SYSROOT_ARM64="$STAGE_ROOT" sh "$GATE_ROOT/tools/qemu/eden-desktop.sh" \
    --arch arm64 --autologin --headless --preset 1280x800 --hidpi 1 --no-audio \
    --img-dir "$IMG_DIR" --prepare-img >"$OUTDIR/prepare-img.log" 2>&1 || {
        tail -n 30 "$OUTDIR/prepare-img.log" >&2
        gate_die "eden-desktop.sh --prepare-img failed"
    }
rm -rf "$STAGE_ROOT"
gate_release_lock
LOCK_HELD=0

ACTIVE_PIPE="$QMP_PIPE"
mkfifo "$QMP_PIPE.in" "$QMP_PIPE.out"

gate_info "[arm64] Booting desktop and sampling red -> green frames"
PASS_RC=0
/usr/bin/python3 - "$GATE_ROOT" "$IMG_DIR" "$OUTDIR" "$PNG_DIR" "$QMP_PIPE" "$HOST_SMALL_OUT" <<'PY' || PASS_RC=$?
import atexit
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path

repo_root, img_dir, out_dir, png_dir, qmp_pipe, host_small_out = sys.argv[1:7]
repo = Path(repo_root)
out_p = Path(out_dir)
png_p = Path(png_dir)
sys.path.insert(0, str(repo / "tools" / "tests" / "desktop-e2e"))

from png_verify import write_checkpoint  # noqa: E402
from qmp_driver import QMPDriver, SerialWatcher, terminate_qemu  # noqa: E402

qemu_cmd = [
    "/bin/sh", str(repo / "tools" / "qemu" / "eden-desktop.sh"),
    "--arch", "arm64", "--autologin", "--headless", "--preset", "1280x800",
    "--hidpi", "1", "--no-audio", "--reuse-img", "--img-dir", img_dir,
    "--qmp", f"pipe:{qmp_pipe}",
]
qerr = open(out_p / "qemu.stderr", "wb")
for _s in (signal.SIGTERM, signal.SIGHUP):
    signal.signal(_s, lambda *_: sys.exit(143))
proc = subprocess.Popen(qemu_cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                        stderr=qerr, bufsize=0, start_new_session=True)
atexit.register(lambda: proc.poll() is None and os.killpg(proc.pid, signal.SIGKILL))
watcher = SerialWatcher(proc, out_p / "serial.log")
qmp = None
seq = 0

def run_guest(cmd: str, wait_s: float = 20.0) -> str:
    global seq
    seq += 1
    bm, em = f"__C2F_B_{seq}__", f"__C2F_E_{seq}__"
    sp = len(watcher.buf)
    raw = ("\n" + f"printf '\\n{bm}\\n'; {cmd}; printf '\\n{em}\\n'" + "\n").encode()
    for i in range(0, len(raw), 40):
        proc.stdin.write(raw[i:i + 40])
        proc.stdin.flush()
        watcher.pump(0.012)
    # Match the printed end marker as its own line, not the literal \n marker
    # text in the echoed command line.
    if not watcher.wait_for(r"(?:^|\n)" + re.escape(em) + r"(?:\n|$)", wait_s,
                            lookback=max(0, len(watcher.buf) - sp)):
        return ""
    txt = watcher.text(sp)
    ei = txt.rfind(em)
    bi = txt.rfind(bm, 0, ei)
    return "" if bi < 0 or ei <= bi else txt[bi + len(bm):ei].strip()

def wait_marker(path: str, timeout_s: float = 8.0) -> bool:
    dl = time.monotonic() + timeout_s
    while time.monotonic() < dl:
        out = run_guest(f"test -f {path} && echo YES || echo NO", wait_s=10.0)
        if "YES" in out:
            return True
        watcher.pump(0.15)
    return False

def center_mean(img):
    cx, cy = img.width // 2, img.height // 2
    return img.mean_rgb(bbox=(cx - 24, cy - 24, cx + 24, cy + 24), step=2)

def point_rgb(img, gx, gy, radius=2):
    cx = int(round(gx))
    cy = int(round(img.height - gy))
    return img.mean_rgb(bbox=(cx - radius, cy - radius, cx + radius + 1, cy + radius + 1))

def is_pink(rgb):
    return rgb[0] >= 200.0 and 60.0 <= rgb[1] <= 210.0 and 60.0 <= rgb[2] <= 210.0 and rgb[0] > rgb[1] + 30.0

def is_red(rgb):
    return rgb[0] >= 220.0 and rgb[1] <= 40.0 and rgb[2] <= 40.0

def is_green(rgb):
    return rgb[1] >= 220.0 and rgb[0] <= 40.0 and rgb[2] <= 40.0

def capture_until(name: str, pred, timeout_s: float = 8.0):
    path = png_p / name
    last_rgb = (-1.0, -1.0, -1.0)
    last_img = None
    dl = time.monotonic() + timeout_s
    while time.monotonic() < dl:
        _, img = qmp.screendump(path, as_png=True)
        last_img = img
        last_rgb = center_mean(img)
        if pred(last_rgb):
            write_checkpoint(img, path, meta={"step": name})
            return True, last_rgb, img
        watcher.pump(0.15)
    if last_img is not None:
        write_checkpoint(last_img, path, meta={"step": name, "matched": False})
    return False, last_rgb, last_img

fails = 0
probe_pid = 0
color_pid = 0
try:
    qmp = QMPDriver.connect_pipe(qmp_pipe, slow_mode=False)
    if not watcher.wait_for(r"login:", 120, lookback=8192):
        raise RuntimeError("timed out waiting for serial login:")
    watcher.send_command("root")
    if not watcher.wait_for(r"(root@localhost[^\n]*# |(#|\$) \s*$)", 30, lookback=8192):
        raise RuntimeError("timed out waiting for root shell prompt")
    watcher.send_command("exec /bin/sh")
    watcher.send_command("echo C2F_SH_OK")
    if not watcher.wait_for(r"(?:^|\n)C2F_SH_OK(?:\r?\n|$)", 20):
        raise RuntimeError("timed out switching to /bin/sh")

    dl = time.monotonic() + 45.0
    while time.monotonic() < dl:
        st = run_guest("test -f /tmp/systemuiserver.ready && test -f /tmp/dock.ready && echo READY || echo WAIT", 15.0)
        if "READY" in st:
            break
        watcher.pump(1.5)
    run_guest("killall -9 alacritty 2>/dev/null || true", 15.0)
    watcher.pump(0.8)

    small_log = "/tmp/calayer-small-view.log"
    small_out = run_guest(
        f"HOME=/var/root /usr/local/bin/HB-APP-calayer-two-frame-probe --small-view >{small_log} 2>&1; echo SMALL_RC=$?",
        30.0,
    )
    small_log_text = run_guest(f"cat {small_log} 2>/dev/null || true", 10.0)
    (out_p / "small-view.log").write_text(small_log_text + "\n", encoding="utf-8")
    for ln in small_log_text.splitlines():
        if ln.strip():
            print(f"  [guest-small] {ln}", flush=True)
    small_rc = re.search(r"SMALL_RC=(\d+)", small_out)
    small_ok = bool(
        small_rc and small_rc.group(1) == "0"
        and "FAILS=0" in small_log_text
        and "HB-APP-CALAYER-SMALL-VIEW-DONE" in small_log_text
    )
    print(f"CHECK small_view_probe_exit: {'PASS' if small_ok else 'FAIL'}", flush=True)
    if not small_ok:
        fails += 1
    def check_lines(text: str):
        return [line.strip() for line in text.splitlines() if line.startswith("CHECK ")]
    host_lines = check_lines(Path(host_small_out).read_text(encoding="utf-8"))
    guest_lines = check_lines(small_log_text)
    parity_ok = bool(host_lines) and host_lines == guest_lines
    print(f"CHECK small_view_matches_macos: {'PASS' if parity_ok else 'FAIL'}", flush=True)
    if not parity_ok:
        print(f"  host CHECK lines: {host_lines}", flush=True)
        print(f"  guest CHECK lines: {guest_lines}", flush=True)
        fails += 1

    color_log = "/tmp/calayer-color.log"
    color_out = run_guest(
        f"rm -f /tmp/calayer-color-* {color_log}; HOME=/var/root /usr/local/bin/HB-APP-calayer-two-frame-probe --color-test >{color_log} 2>&1 </dev/null & echo COLOR_PID=$!",
        20.0,
    )
    cm = re.search(r"COLOR_PID=(\d+)", color_out)
    color_pid = int(cm.group(1)) if cm else 0
    ready_color_init = wait_marker("/tmp/calayer-color-initial.ready", 8.0)
    geom_text = run_guest("cat /tmp/calayer-color-geom 2>/dev/null || true", 10.0)
    gm = re.search(r"GEOM\s+(-?\d+(?:\.\d+)?)\s+(-?\d+(?:\.\d+)?)", geom_text)
    gx = float(gm.group(1)) if gm else -1.0
    gy = float(gm.group(2)) if gm else -1.0
    color_initial_ok = False
    initial_rgb = (-1.0, -1.0, -1.0)
    if ready_color_init and gm:
        last_img = None
        dl = time.monotonic() + 5.0
        while time.monotonic() < dl:
            _, img = qmp.screendump(png_p / "color-initial.png", as_png=True)
            last_img = img
            rgb = point_rgb(img, gx, gy)
            if is_pink(rgb):
                write_checkpoint(img, png_p / "color-initial.png", meta={"step": "color-initial"})
                initial_rgb = rgb
                color_initial_ok = True
                break
            watcher.pump(0.1)
        if not color_initial_ok and last_img is not None:
            write_checkpoint(last_img, png_p / "color-initial.png",
                             meta={"step": "color-initial", "matched": False})
    print(
        f"CHECK color_initial_pink: {'PASS' if color_initial_ok else 'FAIL'}"
        f" rgb=({initial_rgb[0]:.1f},{initial_rgb[1]:.1f},{initial_rgb[2]:.1f})",
        flush=True,
    )
    if not color_initial_ok:
        fails += 1

    run_guest("touch /tmp/calayer-color-go", 10.0)
    ready_color_done = wait_marker("/tmp/calayer-color-done.ready", 10.0)
    watcher.pump(0.3)
    _, final_img = qmp.screendump(png_p / "color-final.png", as_png=True)
    final_rgb = point_rgb(final_img, gx, gy) if gm else (-1.0, -1.0, -1.0)
    write_checkpoint(final_img, png_p / "color-final.png", meta={"step": "color-final"})

    run_guest("touch /tmp/calayer-color-exit", 10.0)
    color_exited = False
    dl = time.monotonic() + 6.0
    while time.monotonic() < dl:
        watcher.pump(0.2)
        if color_pid > 0:
            st = run_guest(f"kill -0 {color_pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", 10.0)
            if "ALIVE=0" in st:
                color_exited = True
                break
    color_log_text = run_guest(f"cat {color_log} 2>/dev/null || true", 10.0)
    (out_p / "color.log").write_text(color_log_text + "\n", encoding="utf-8")
    for ln in color_log_text.splitlines():
        if ln.strip():
            print(f"  [guest-color] {ln}", flush=True)
    rm = re.search(r"COLOR_REDRAWS=(\d+)", color_log_text)
    redraws = int(rm.group(1)) if rm else 0
    color_redraws_ok = bool(ready_color_done and redraws >= 6)
    print(f"CHECK color_redraws_6: {'PASS' if color_redraws_ok else 'FAIL'} redraws={redraws}", flush=True)
    if not color_redraws_ok:
        fails += 1
    if initial_rgb[0] >= 0.0 and final_rgb[0] >= 0.0:
        color_delta = max(abs(initial_rgb[i] - final_rgb[i]) for i in range(3))
    else:
        color_delta = 999.0
    color_stable_ok = bool(
        color_initial_ok and ready_color_done and color_delta <= 2.0
    )
    print(
        f"CHECK color_stable: {'PASS' if color_stable_ok else 'FAIL'}"
        f" initial_rgb=({initial_rgb[0]:.1f},{initial_rgb[1]:.1f},{initial_rgb[2]:.1f})"
        f" final_rgb=({final_rgb[0]:.1f},{final_rgb[1]:.1f},{final_rgb[2]:.1f})"
        f" delta={color_delta:.1f}",
        flush=True,
    )
    if not color_stable_ok:
        fails += 1
    color_ok = bool(
        color_exited
        and color_redraws_ok
        and "FAILS=0" in color_log_text
        and "HB-APP-CALAYER-COLOR-DONE" in color_log_text
    )
    print(f"CHECK color_probe_exit: {'PASS' if color_ok else 'FAIL'}", flush=True)
    if not color_ok:
        fails += 1
    color_pid = 0

    probe_log = "/tmp/calayer-two-frame.log"
    out = run_guest(
        f"rm -f /tmp/calayer-two-frame-*; HOME=/var/root /usr/local/bin/HB-APP-calayer-two-frame-probe >{probe_log} 2>&1 </dev/null & echo PROBE_PID=$!",
        20.0,
    )
    m = re.search(r"PROBE_PID=(\d+)", out)
    probe_pid = int(m.group(1)) if m else 0
    ready_red = wait_marker("/tmp/calayer-two-frame-red.ready")
    red_ok, red_rgb, _ = capture_until("red.png", is_red)
    print(f"CHECK red_marker: {'PASS' if ready_red else 'FAIL'}", flush=True)
    print(f"CHECK red_frame_on_screen: {'PASS' if red_ok else 'FAIL'} center_rgb=({red_rgb[0]:.1f},{red_rgb[1]:.1f},{red_rgb[2]:.1f})", flush=True)
    if not red_ok:
        fails += 1

    run_guest("touch /tmp/calayer-two-frame-go-green", 10.0)
    ready_green = wait_marker("/tmp/calayer-two-frame-green.ready")
    green_ok, green_rgb, _ = capture_until("green.png", is_green)
    print(f"CHECK green_marker: {'PASS' if ready_green else 'FAIL'}", flush=True)
    print(f"CHECK green_frame_on_screen: {'PASS' if green_ok else 'FAIL'} center_rgb=({green_rgb[0]:.1f},{green_rgb[1]:.1f},{green_rgb[2]:.1f})", flush=True)
    if not green_ok:
        fails += 1

    run_guest("touch /tmp/calayer-two-frame-exit", 10.0)
    exited = False
    dl = time.monotonic() + 6.0
    while time.monotonic() < dl:
        watcher.pump(0.2)
        if probe_pid > 0:
            st = run_guest(f"kill -0 {probe_pid} 2>/dev/null && echo ALIVE=1 || echo ALIVE=0", 10.0)
            if "ALIVE=0" in st:
                exited = True
                break
    log = run_guest(f"cat {probe_log} 2>/dev/null || true", 10.0)
    (out_p / "probe.log").write_text(log + "\n", encoding="utf-8")
    for ln in log.splitlines():
        if ln.strip():
            print(f"  [guest] {ln}", flush=True)
    dc = re.search(r"DISPLAY_COUNT=(\d+)", log)
    display_count = int(dc.group(1)) if dc else 0
    print(f"CHECK probe_exit: {'PASS' if exited else 'FAIL'}", flush=True)
    if not exited:
        fails += 1
    print(f"CHECK display_count_ge2: {'PASS' if display_count >= 2 else 'FAIL'} displays={display_count}", flush=True)
    if display_count < 2:
        fails += 1
finally:
    for _pid in (probe_pid, color_pid):
        if _pid > 0:
            try:
                run_guest(f"kill -9 {_pid} 2>/dev/null || true", 8.0)
            except Exception:
                pass
    try:
        if qmp is not None:
            terminate_qemu(proc, qmp, 5)
        else:
            proc.terminate()
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    qerr.close()

print(f"CHECKS=12", flush=True)
print(f"FAILS={fails}", flush=True)
print("HB-APP-CALAYER-TWO-FRAME-PROBE-DONE", flush=True)
sys.exit(0 if fails == 0 else 1)
PY
if [ "$PASS_RC" -ne 0 ]; then
    gate_die "two-frame on-screen red/green check FAILED (rc=$PASS_RC); log=$OUTDIR"
fi
gate_assert_serial_clean "$OUTDIR/serial.log"
gate_info "HB-APP-CALAYER-TWO-FRAME-PASS"
