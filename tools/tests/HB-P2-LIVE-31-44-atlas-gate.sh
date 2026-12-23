#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-31-44-atlas-gate.sh -- Real live arm64@2x desktop HID/WM gate for:
#   - P2-LIVE-31: Atlas post-drag (+250,+80 pt) 1st real HID click on Downloads
#     sidebar row navigates to Downloads.
#   - P2-LIVE-44: Atlas Zoom pill click at 2x zooms and 2nd click un-zooms
#     (restores frame with zero W7SKY wm drag-start on the un-zoom click).
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-31-44-atlas-gate.sh --self-test
#   sh tools/tests/HB-P2-LIVE-31-44-atlas-gate.sh --arch arm64
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
PASS_ARGS=""
for arg in "$@"; do
    case "$arg" in
        --self-test)
            SELF_TEST=1
            ;;
        *)
            PASS_ARGS="$PASS_ARGS $arg"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ]; then
    gate_init "P2-LIVE-31-44-ATLAS" --arch both
else
    # shellcheck disable=SC2086
    gate_init "P2-LIVE-31-44-ATLAS" $PASS_ARGS
fi

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/filer/p2_live31_44_atlas_geometry_test.c"
GEOM_HDR="$GATE_ROOT/CoreServices/Filer/FLWindowGeometry.h"
CTRL_SRC="$GATE_ROOT/CoreServices/Filer/FLBrowserController.m"
SIDEBAR_SRC="$GATE_ROOT/CoreServices/Filer/FLSidebarView.m"

# 1. Host ASan/UBSan unit test + static analysis
gate_info "Running P2-LIVE-31/44 host ASan/UBSan unit test"
gate_verify_code --asan "$UNIT_SRC" -- -I"$GATE_ROOT/include" -std=c11 -lm
gate_info "Running static analysis on FLWindowGeometry.h, FLBrowserController.m, FLSidebarView.m"
gate_verify_code "$GEOM_HDR" "$CTRL_SRC" "$SIDEBAR_SRC"

# 2. Source-level wiring assertions (no dead shadow helpers; real production wiring)
gate_info "Checking FLWindowGeometry and post-drag sidebar wiring"
grep -q '#include "FLWindowGeometry.h"' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing #include \"FLWindowGeometry.h\""
grep -q 'fl_standard_zoom_frame(' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing fl_standard_zoom_frame() call"
grep -q 'fl_frame_needs_clamp(' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing fl_frame_needs_clamp() call"
grep -q 'setFrame:clamped display:YES' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing display:YES redraw when clamping"
grep -q 'syncLayoutAfterWindowMove' "$CTRL_SRC" || \
    gate_die "FLBrowserController.m missing syncLayoutAfterWindowMove call"
grep -q 'FL_SIDEBAR_ROW_PITCH_PT' "$SIDEBAR_SRC" || \
    gate_die "FLSidebarView.m missing FL_SIDEBAR_ROW_PITCH_PT pitch-band hit-test"
if grep -Eq 'fl_csd_hit_test_px|fl_sidebar_hit_test_flipped_pt|fl_screen_px_to_sidebar_flipped_pt' "$GEOM_HDR"; then
    gate_die "FLWindowGeometry.h still contains dead shadow helpers"
fi

# 3. Binary hygiene on all requested architectures
for arch in $GATE_ARCHES; do
    gate_arch_vars "$arch"
    ATLAS_BIN="$EDEN_SYSROOT/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas"
    [ -f "$ATLAS_BIN" ] || gate_die "Missing $arch Atlas binary: $ATLAS_BIN"
    gate_info "Verifying $arch Atlas binary hygiene"
    gate_verify_bin "$arch" "$ATLAS_BIN"
done

if [ "$SELF_TEST" -eq 1 ] || [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS: P2-LIVE-31-44-ATLAS self-test (FAILS=0)"
    exit 0
fi

# 4. Real live arm64@2x desktop HID/WM verification via eden-desktop.sh + pipe-QMP
ARCH=""
for arch in $GATE_ARCHES; do
    ARCH="$arch"
    break
done
[ "$ARCH" = "arm64" ] || gate_die "Live desktop HID/WM gate is restricted to arm64 HVF only (got '$ARCH')"
gate_arch_vars "$ARCH"

BOOT_SLOT=""
release_bootslot() {
    if [ -n "$BOOT_SLOT" ]; then
        rm -f "$GATE_COORD/bootslot.$BOOT_SLOT/owner"
        rmdir "$GATE_COORD/bootslot.$BOOT_SLOT" 2>/dev/null || true
        BOOT_SLOT=""
    fi
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    while [ -z "$BOOT_SLOT" ]; do
        for _n in ${BOOT_SLOTS:-1 2 3 4 5 6 7 8}; do
            if mkdir "$GATE_COORD/bootslot.$_n" 2>/dev/null; then
                BOOT_SLOT="$_n"
                break
            fi
            _o=$(awk '{print $2; exit}' "$GATE_COORD/bootslot.$_n/owner" 2>/dev/null || true)
            if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
                rm -rf "$GATE_COORD/bootslot.$_n"
            fi
        done
        [ -n "$BOOT_SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || gate_die "Timed out waiting for bootslot"
        sleep 2
    done
    printf '%s %s boot\n' "$GATE_ID" "$$" > "$GATE_COORD/bootslot.$BOOT_SLOT/owner"
}

acquire_bootslot
WORKDIR=$(mktemp -d "${TMPDIR:-/tmp}/hb-p2-live31-44.XXXXXX")
IMG_DIR="$WORKDIR/img"
QMP_PREFIX="$WORKDIR/qmp"
RUN_DIR="$GATE_OUT/$ARCH"
mkdir -p "$RUN_DIR" "$IMG_DIR"
SERIAL="$RUN_DIR/serial-${ARCH}.log"
SHOT_DIR="$RUN_DIR/shots"
mkdir -p "$SHOT_DIR"
rm -f "$SERIAL"
mkfifo "${QMP_PREFIX}.in" "${QMP_PREFIX}.out"

cleanup() {
    rm -rf "$WORKDIR"
    release_bootslot
}
trap cleanup EXIT INT TERM

gate_info "Booting $ARCH 2560x1600@2x live desktop for real HID/WM Atlas verification (slot=$BOOT_SLOT)"
PY_RC=0
python3 -u - "$GATE_ROOT" "$ARCH" "$EDEN_SYSROOT" "$IMG_DIR" "$SERIAL" "$QMP_PREFIX" "$SHOT_DIR" <<'PY' || PY_RC=$?
import os, re, subprocess, sys, time

root, arch, sysroot_dir, img_dir, serial_log, qmp_prefix, shot_dir = sys.argv[1:8]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver

SW = 2560.0
SH = 1600.0
SCALE = 2.0

# Canonical HarmonyMetrics.h & FLWindowGeometry.h constants (pt -> px @2x)
HM_CSD_TITLEBAR_H_PT = 32.0
HM_CSD_CTRL_SIZE_PT = 16.0
HM_CSD_CTRL_INSET_PT = 10.0
HM_CSD_CTRL_GAP_PT = 8.0

FL_SIDEBAR_TOP_PAD_PT = 12.0
FL_SIDEBAR_HEADER_PITCH_PT = 22.0
FL_SIDEBAR_ROW_HEIGHT_PT = 28.0
FL_SIDEBAR_ROW_PITCH_PT = 30.0
DOWNLOADS_ROW_INDEX = 3  # Favorites: Desktop(0), Applications(1), Documents(2), Downloads(3), Home(4)

ZOOM_OFFSET_X_PX = int(round((HM_CSD_CTRL_INSET_PT + 2.0 * (HM_CSD_CTRL_SIZE_PT + HM_CSD_CTRL_GAP_PT) + HM_CSD_CTRL_SIZE_PT * 0.5) * SCALE))
ZOOM_OFFSET_Y_PX = int(round((HM_CSD_TITLEBAR_H_PT * 0.5) * SCALE))
DRAG_START_OFF_X_PX = int(round(180.0 * SCALE))
DRAG_START_OFF_Y_PX = int(round((HM_CSD_TITLEBAR_H_PT * 0.5) * SCALE))
DRAG_DX_PX = int(round(250.0 * SCALE))
DRAG_DY_PX = int(round(80.0 * SCALE))
DOWNLOADS_OFF_X_PX = int(round(80.0 * SCALE))
DOWNLOADS_OFF_Y_PX = int(round((HM_CSD_TITLEBAR_H_PT + FL_SIDEBAR_TOP_PAD_PT + FL_SIDEBAR_HEADER_PITCH_PT + DOWNLOADS_ROW_INDEX * FL_SIDEBAR_ROW_PITCH_PT + FL_SIDEBAR_ROW_HEIGHT_PT * 0.5) * SCALE))

vm_env = os.environ.copy()
vm_env["EDEN_SYSROOT_ARM64"] = sysroot_dir
cmd = [
    "sh", os.path.join(root, "tools/qemu/eden-desktop.sh"),
    "--arch", arch,
    "--autologin",
    "--headless",
    "--preset", "2560x1600",
    "--hidpi", "2",
    "--no-audio",
    "--img-dir", img_dir,
    "--qmp", f"pipe:{qmp_prefix}",
    "--serial-log", serial_log,
]
proc = subprocess.Popen(cmd, env=vm_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def read_serial():
    if not os.path.exists(serial_log):
        return ""
    with open(serial_log, "r", errors="replace") as f:
        return f.read()

def wait_serial(pattern, timeout=90.0, start_pos=0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        txt = read_serial()[start_pos:]
        m = re.search(pattern, txt)
        if m:
            return m, txt
        if proc.poll() is not None:
            raise RuntimeError(f"QEMU exited early (rc={proc.returncode}) waiting for: {pattern}")
        time.sleep(0.35)
    raise RuntimeError(f"Timed out waiting for serial pattern: {pattern}")

fails = 0
def check(name, cond, detail):
    global fails
    status = "PASS" if cond else "FAIL"
    if not cond:
        fails += 1
    print(f"  [{arch}@2x] {status} {name}: {detail}", flush=True)

qmp = None
try:
    qmp = QMPDriver.connect_pipe(qmp_prefix)
    # Wait for desktop session + Alacritty window (height >= 800px, skipping 52px menu bar)
    m_term, _ = wait_serial(
        r"W6SKY 30263 create wid=(\d+) bounds=0,(\d+),(\d+),([89]\d\d|\d{4,})",
        timeout=120.0,
    )
    term_wid = int(m_term.group(1))
    tx, ty, tw, th = 0, int(m_term.group(2)), int(m_term.group(3)), int(m_term.group(4))
    check("DESKTOP_READY", True, f"terminal wid={term_wid} bounds=({tx},{ty},{tw},{th})")
    time.sleep(3.5)

    # Focus terminal window and launch Atlas.app in real live GUI mode (NOT --self-test)
    # Use a guaranteed-writable HOME so lazy Downloads creation on 1st sidebar click works.
    qmp.click(tx + 120, ty + th - 120, sw=SW, sh=SH)
    time.sleep(0.8)
    launch_mark = len(read_serial())
    qmp.type_text(
        "rm -rf /tmp/atlas-live-home/Downloads; "
        "mkdir -p /tmp/atlas-live-home/Desktop /tmp/atlas-live-home/Documents /tmp/atlas-live-home/.Trash; "
        "HOME=/tmp/atlas-live-home FILER_GATE_READY_MARKER=1 "
        "/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas >/dev/console 2>&1 &\n"
    )

    m_launch, _ = wait_serial(r"FILER_LAUNCH_READY=([^\r\n]+)", timeout=45.0, start_pos=launch_mark)
    launch_path = m_launch.group(1).strip()
    check("ATLAS_LAUNCH_LIVE", True, f"initial_path={launch_path}")

    # Find Atlas window creation bounds in serial log since launch_mark
    post_launch = read_serial()[launch_mark:]
    win_matches = list(re.finditer(r"W6SKY 30263 create wid=(\d+) bounds=(-?\d+),(-?\d+),(\d+),(\d+)", post_launch))
    # Pick the main Atlas browser window (width >= 1400px @2x, height >= 900px @2x)
    atlas_win = None
    for wm in win_matches:
        ww, wh = int(wm.group(4)), int(wm.group(5))
        if ww >= 1400 and wh >= 900:
            atlas_win = (int(wm.group(1)), int(wm.group(2)), int(wm.group(3)), ww, wh)
    if atlas_win is None:
        raise RuntimeError(f"Could not find Atlas main window create line in serial log ({len(win_matches)} creates)")
    awid, ax, ay, aw, ah = atlas_win
    check("ATLAS_WINDOW_BOUNDS", True, f"wid={awid} bounds=({ax},{ay},{aw},{ah})")
    time.sleep(1.5)
    qmp.screendump(os.path.join(shot_dir, "01-atlas-initial.png"), as_png=True)

    # ------------------------------------------------------------------
    # P2-LIVE-31: Drag Atlas titlebar by +250,+80 pt (+500,+160 px @2x),
    # then send a SINGLE real HID click on the Downloads sidebar row.
    # ------------------------------------------------------------------
    drag_mark = len(read_serial())
    dsx = ax + DRAG_START_OFF_X_PX
    dsy = ay + DRAG_START_OFF_Y_PX
    dex = min(int(SW) - 40, dsx + DRAG_DX_PX)
    dey = min(int(SH) - 40, dsy + DRAG_DY_PX)
    qmp.drag(dsx, dsy, dex, dey, steps=18, sw=SW, sh=SH)
    time.sleep(1.0)

    m_drag_start, _ = wait_serial(rf"W7SKY wm drag-start wid={awid} at \((-?\d+),(-?\d+)\) origin=\((-?\d+),(-?\d+)\)",
                                  timeout=15.0, start_pos=drag_mark)
    m_drag_end, _ = wait_serial(rf"W7SKY wm drag-end wid={awid} origin=\((-?\d+),(-?\d+)\)",
                                timeout=15.0, start_pos=drag_mark)
    nx, ny = int(m_drag_end.group(1)), int(m_drag_end.group(2))
    moved_dx, moved_dy = nx - ax, ny - ay
    check("P2_LIVE_31_TITLEBAR_DRAG", (moved_dx > 100 and moved_dy > 40),
          f"wid={awid} ({ax},{ay}) -> ({nx},{ny}) delta=({moved_dx},{moved_dy})px")
    qmp.screendump(os.path.join(shot_dir, "02-atlas-post-drag.png"), as_png=True)

    # Single real HID click on Downloads sidebar row using live post-drag origin (nx, ny)
    dl_x = nx + DOWNLOADS_OFF_X_PX
    dl_y = ny + DOWNLOADS_OFF_Y_PX
    nav_mark = len(read_serial())
    qmp.click(dl_x, dl_y, sw=SW, sh=SH)
    try:
        m_nav, _ = wait_serial(r"FILER_NAV_READY=([^\r\n]+)", timeout=12.0, start_pos=nav_mark)
        nav_path = m_nav.group(1).strip()
        check("P2_LIVE_31_FIRST_CLICK_DOWNLOADS", nav_path.endswith("/Downloads"),
              f"1st click at ({dl_x},{dl_y}) navigated to {nav_path}")
    except RuntimeError:
        check("P2_LIVE_31_FIRST_CLICK_DOWNLOADS", False,
              f"1st click at ({dl_x},{dl_y}) produced no FILER_NAV_READY within 12s")
    time.sleep(0.8)
    qmp.screendump(os.path.join(shot_dir, "03-atlas-downloads.png"), as_png=True)

    # ------------------------------------------------------------------
    # P2-LIVE-44: Click Zoom pill center at 2x -> verify zoom, then click
    # zoomed Zoom pill center again -> verify un-zoom with 0 wm drag-start.
    # ------------------------------------------------------------------
    zoom1_x = nx + ZOOM_OFFSET_X_PX
    zoom1_y = ny + ZOOM_OFFSET_Y_PX
    z1_mark = len(read_serial())
    qmp.click(zoom1_x, zoom1_y, sw=SW, sh=SH)
    time.sleep(1.0)
    try:
        m_z1, z1_txt = wait_serial(
            r"FILER_FRAME_PX=(-?\d+),(-?\d+),(\d+),(\d+)",
            timeout=12.0, start_pos=z1_mark)
        zx, zy, zw, zh = (int(m_z1.group(i)) for i in range(1, 5))
        z1_drag = bool(re.search(rf"W7SKY wm drag-start wid={awid}", z1_txt))
        check("P2_LIVE_44_ZOOM_IN", (zw > aw and zh > ah and not z1_drag),
              f"click=({zoom1_x},{zoom1_y}) zoomed rect=({zx},{zy},{zw},{zh}) drag_start={z1_drag}")
    except RuntimeError:
        z1_txt = read_serial()[z1_mark:]
        z1_drag = bool(re.search(rf"W7SKY wm drag-start wid={awid}", z1_txt))
        check("P2_LIVE_44_ZOOM_IN", False,
              f"click=({zoom1_x},{zoom1_y}) did not zoom (drag_start={z1_drag})")
        zx, zy, zw, zh = nx, ny, aw, ah
    qmp.screendump(os.path.join(shot_dir, "04-atlas-zoomed.png"), as_png=True)

    # Second click: click the ZOOMED Zoom pill center to un-zoom
    zoom2_x = zx + ZOOM_OFFSET_X_PX
    zoom2_y = zy + ZOOM_OFFSET_Y_PX
    z2_mark = len(read_serial())
    qmp.click(zoom2_x, zoom2_y, sw=SW, sh=SH)
    time.sleep(1.0)
    try:
        m_z2, z2_txt = wait_serial(
            r"FILER_FRAME_PX=(-?\d+),(-?\d+),(\d+),(\d+)",
            timeout=12.0, start_pos=z2_mark)
        ux, uy, uw, uh = (int(m_z2.group(i)) for i in range(1, 5))
        z2_drag = bool(re.search(rf"W7SKY wm drag-start wid={awid}", z2_txt))
        check("P2_LIVE_44_UNZOOM_NO_DRAG", (uw < zw and uh < zh and not z2_drag),
              f"click=({zoom2_x},{zoom2_y}) restored rect=({ux},{uy},{uw},{uh}) drag_start={z2_drag}")
    except RuntimeError:
        z2_txt = read_serial()[z2_mark:]
        z2_drag = bool(re.search(rf"W7SKY wm drag-start wid={awid}", z2_txt))
        check("P2_LIVE_44_UNZOOM_NO_DRAG", False,
              f"click=({zoom2_x},{zoom2_y}) did not un-zoom (drag_start={z2_drag})")
    qmp.screendump(os.path.join(shot_dir, "05-atlas-unzoomed.png"), as_png=True)

    # Check for zero Atlas/Filer crash reports in guest (click exposed left strip of centered Alacritty)
    alacritty_x = max(500, min(ux - 60, 580)) if 'ux' in locals() else 540
    qmp.click(alacritty_x, 500, sw=SW, sh=SH)
    time.sleep(0.8)
    cr_mark = len(read_serial())
    qmp.type_text(
        'N=$(find /Library/Logs/DiagnosticReports -maxdepth 1 \\( -name "*.crash" -o -name "*.ips" \\) 2>/dev/null '
        '| grep -E "Atlas|Filer" | wc -l | tr -d " "); '
        'echo "ATLAS_CRASH_COUNT=$N" >/dev/console\n'
    )
    m_cr, _ = wait_serial(r"ATLAS_CRASH_COUNT=(\d+)", timeout=15.0, start_pos=cr_mark)
    crash_n = int(m_cr.group(1))
    check("ZERO_ATLAS_CRASHES", crash_n == 0, f"crash_count={crash_n}")
finally:
    if qmp is not None:
        try:
            qmp.quit()
            qmp.close()
        except Exception:
            pass
    proc.terminate()
    try:
        proc.wait(timeout=10)
    except subprocess.TimeoutExpired:
        proc.kill()

sys.exit(0 if fails == 0 else 1)
PY

[ "$PY_RC" -eq 0 ] || gate_die "Live arm64@2x HID/WM Atlas gate failed (rc=$PY_RC, see $SERIAL)"
gate_assert_serial_clean "$SERIAL"
echo "PASS: P2-LIVE-31-44-ATLAS ($ARCH@2x live HID/WM post-drag Downloads + Zoom/Un-zoom verified, FAILS=0)"
