#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-29-unlock-strip-gate.sh -- P2-LIVE-29 SystemUIServer post-unlock
# status strip gate (eliminates bare fallback clock flash after Ctrl+Cmd+Q -> unlock).
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-29-unlock-strip-gate.sh --unit-only
#   sh tools/tests/HB-P2-LIVE-29-unlock-strip-gate.sh --self-test
#   sh tools/tests/HB-P2-LIVE-29-unlock-strip-gate.sh --arch arm64
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

SELF_TEST=0
UNIT_ONLY=0
PASS_ARGS=""
for arg in "$@"; do
    case "$arg" in
        --self-test)
            SELF_TEST=1
            ;;
        --unit-only)
            UNIT_ONLY=1
            ;;
        *)
            PASS_ARGS="$PASS_ARGS $arg"
            ;;
    esac
done

if [ "$SELF_TEST" -eq 1 ] || [ "$UNIT_ONLY" -eq 1 ]; then
    gate_init "P2-LIVE-29-UNLOCK-STRIP" --arch both
else
    # shellcheck disable=SC2086
    gate_init "P2-LIVE-29-UNLOCK-STRIP" $PASS_ARGS
fi

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/systemuiserver/p2_live29_unlock_strip_test.c"
STRIP_HDR="$GATE_ROOT/CoreServices/SystemUIServer/SUIStatusStrip.h"
STRIP_SRC="$GATE_ROOT/CoreServices/SystemUIServer/SUIStatusStrip.m"
OLD_LOCK_HDR="$GATE_ROOT/CoreServices/SystemUIServer/StatusStripLockState.h"
SUI_SRC="$GATE_ROOT/CoreServices/SystemUIServer/SystemUIServer.m"
METRICS_HDR="$GATE_ROOT/include/eden/HarmonyMetrics.h"

# Ensure HarmonyTheme.car exists for host HSUITheme loading.
THEME_CAR="${EDEN_HARMONY_THEME_PATH:-$GATE_BUILD/sysroot-arm64/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car}"
if [ ! -f "$THEME_CAR" ]; then
    python3 "$GATE_ROOT/tools/build-harmony-theme.py" --arch arm64 >/dev/null
    THEME_CAR="$GATE_BUILD/sysroot-arm64/System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car"
fi
[ -f "$THEME_CAR" ] || gate_die "HarmonyTheme.car missing: $THEME_CAR"

# 1. Host ASan/UBSan unit test (links real SUIStatusStrip + HarmonyShellUI) + static checks
gate_info "Running P2-LIVE-29 host ASan/UBSan unit test"
EDEN_HARMONY_THEME_PATH="$THEME_CAR" gate_verify_code --asan "$UNIT_SRC" -- \
    -fno-objc-arc -DHSUI_HOST_TEST=1 -Wno-unused-parameter -Wno-sign-compare \
    "-I$GATE_ROOT/include" \
    "-I$GATE_ROOT/CoreServices" \
    "-I$GATE_ROOT/CoreServices/HarmonyShellUI" \
    "-I$GATE_ROOT/CoreServices/SystemUIServer" \
    "-I$GATE_ROOT/PrivateFrameworks" \
    "-I$GATE_ROOT/PrivateFrameworks/CoreUI" \
    "-I$GATE_ROOT/contrib/lzfse/src" \
    "$GATE_ROOT/CoreServices/HarmonyShellUI/HSUITheme.m" \
    "$GATE_ROOT/CoreServices/HarmonyShellUI/HSUICanvas.m" \
    "$GATE_ROOT/CoreServices/HarmonyShellUI/HSUISurfaceWindow.m" \
    "$GATE_ROOT/CoreServices/SystemUIServer/SUIStatusStrip.m" \
    "$GATE_ROOT/PrivateFrameworks/CoreUI/HarmonyTheme.c" \
    "$GATE_ROOT/PrivateFrameworks/CoreUI/car.c" \
    "$GATE_ROOT/PrivateFrameworks/CoreUI/bom.c" \
    "$GATE_ROOT/PrivateFrameworks/CoreUI/lzfse.c" \
    "$GATE_ROOT/PrivateFrameworks/CoreUI/deepmap2.c" \
    "$GATE_ROOT/contrib/lzfse/src/lzfse_decode.c" \
    "$GATE_ROOT/contrib/lzfse/src/lzfse_decode_base.c" \
    "$GATE_ROOT/contrib/lzfse/src/lzfse_fse.c" \
    "$GATE_ROOT/contrib/lzfse/src/lzvn_decode_base.c" \
    -framework Foundation -framework CoreGraphics -framework CoreText \
    -framework CoreFoundation -framework IOSurface -lz -lm

if [ "$UNIT_ONLY" -eq 1 ]; then
    echo "P2-LIVE-29-UNLOCK-STRIP: UNIT-ONLY PASS"
    exit 0
fi

gate_info "Running static analysis on SUIStatusStrip and SystemUIServer.m"
gate_verify_code "$STRIP_HDR" "$STRIP_SRC" "$SUI_SRC"

# 2. Source-level wiring & legacy StatusStripLockState removal assertions
gate_info "Checking SUIStatusStrip lock wiring and StatusStripLockState removal"
[ ! -e "$OLD_LOCK_HDR" ] || \
    gate_die "Legacy StatusStripLockState.h must be deleted: $OLD_LOCK_HDR"
if grep -q 'StatusStripLockState.h' "$SUI_SRC"; then
    gate_die "SystemUIServer.m still references retired StatusStripLockState.h"
fi
grep -q 'SUIStatusStripSetLocked(' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing SUIStatusStripSetLocked() call"
grep -q 'SUIStatusStripHitTest(' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing SUIStatusStripHitTest() call"
grep -q 'CA_SHIELD_STATE_NOTIFY_NAME' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing CA_SHIELD_STATE_NOTIFY_NAME wiring"
grep -q 'kept strip alive' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing lock-shield keep-alive log marker"
grep -q 'rendered before order-above' "$SUI_SRC" || \
    gate_die "SystemUIServer.m missing unlock render-before-order-above log marker"
grep -q 'if (!strip || strip->locked)' "$STRIP_SRC" || \
    gate_die "SUIStatusStrip.m missing locked input guard in SUIStatusStripHitTest"
grep -q 'SUIStatusStripOrderAbove(strip)' "$STRIP_SRC" || \
    gate_die "SUIStatusStrip.m missing unlock render-before-order-above ordering"

for dead_sym in order_strip_out theme_dirty_while_locked sui_lock_note_theme_change sui_lock_transition sui_lock_input_allowed; do
    if grep -q "$dead_sym" "$STRIP_HDR" "$STRIP_SRC" "$SUI_SRC"; then
        gate_die "Dead symbol '$dead_sym' still present in SUIStatusStrip or SystemUIServer.m"
    fi
done

# 3. Binary hygiene on all requested architectures
for arch in $GATE_ARCHES; do
    gate_arch_vars "$arch"
    SUI_BIN="$EDEN_SYSROOT/System/Library/CoreServices/SystemUIServer"
    [ -f "$SUI_BIN" ] || gate_die "Missing $arch SystemUIServer binary: $SUI_BIN"
    gate_info "Verifying $arch SystemUIServer binary hygiene"
    gate_verify_bin "$arch" "$SUI_BIN"
done

# 4. Self-test pixel detector (proves full strip PASSES and bare-clock-only FAILS)
gate_info "Running negative/positive self-test on status-strip pixel verifier"
python3 - "$GATE_ROOT" "$METRICS_HDR" <<'PY'
import os, re, sys

root, metrics_hdr = sys.argv[1:3]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from png_verify import FrameImage

with open(metrics_hdr, "r", encoding="utf-8") as f:
    m = re.search(r"#define\s+HM_MENUBAR_HEIGHT_PT\s+([0-9.]+)", f.read())
if not m:
    raise RuntimeError(f"HM_MENUBAR_HEIGHT_PT not found in {metrics_hdr}")
bar_h = int(round(float(m.group(1))))

w, h = 1280, bar_h + 16
bg = (240, 242, 246)
fg = (24, 26, 30)

def make_strip(present):
    buf = bytearray([bg[0], bg[1], bg[2]] * (w * h))
    slots = {
        "sound": (1060, 28),
        "wifi": (1092, 28),
        "appearance": (1124, 28),
        "clock": (1186, 84),
    }
    for name, (cx, sw) in slots.items():
        if name not in present:
            continue
        x0 = cx - sw // 4
        x1 = cx + sw // 4
        for y in range(bar_h // 4, bar_h - bar_h // 4):
            for x in range(x0, x1):
                idx = (y * w + x) * 3
                buf[idx:idx + 3] = bytes(fg)
    return FrameImage(w, h, bytes(buf)), slots

def check_strip(img, slots, scale=1):
    bar_px = int(round(bar_h * scale))
    bg_x0 = max(0, int(round((slots["sound"][0] - 28) * scale)))
    bg_x1 = max(bg_x0 + 4, int(round((slots["sound"][0] - 18) * scale)))
    bg_rgb = img.mean_rgb((bg_x0, 2, bg_x1, max(4, bar_px - 2)))
    min_ink = int(10 * scale * scale)
    missing = []
    for name, (cx, sw) in slots.items():
        x0 = max(0, int(round((cx - sw / 2.0) * scale)))
        x1 = min(img.width, int(round((cx + sw / 2.0) * scale)))
        ink = 0
        for y in range(1, min(img.height, bar_px - 1)):
            for x in range(x0, x1):
                r, g, b = img.pixel(x, y)
                if abs(r - bg_rgb[0]) + abs(g - bg_rgb[1]) + abs(b - bg_rgb[2]) >= 36:
                    ink += 1
        if ink < min_ink:
            missing.append(name)
    return missing

img_full, slots = make_strip({"sound", "wifi", "appearance", "clock"})
miss_full = check_strip(img_full, slots)
if miss_full:
    raise RuntimeError(f"Self-test positive failed; missing={miss_full}")

img_bare, _ = make_strip({"clock"})
miss_bare = check_strip(img_bare, slots)
if set(miss_bare) != {"sound", "wifi", "appearance"}:
    raise RuntimeError(f"Self-test negative failed; expected sound/wifi/appearance missing, got {miss_bare}")
print("pixel-verifier self-test OK: full=0 missing, bare-clock=3 missing (sound,wifi,appearance)")
PY

if [ "$SELF_TEST" -eq 1 ] || [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS: P2-LIVE-29-UNLOCK-STRIP self-test (FAILS=0)"
    exit 0
fi

# 5. Live arm64 VM path (Ctrl+Cmd+Q lock -> eden unlock -> QMP screendump pixel check)
ARCH="arm64"
for arch in $GATE_ARCHES; do
    ARCH="$arch"
    break
done
gate_arch_vars "$ARCH"

WORKDIR=$(mktemp -d "${TMPDIR:-/tmp}/hb-p2-live29.XXXXXX")
IMG_DIR="$WORKDIR/img"
SERIAL="$GATE_OUT/serial-${ARCH}.log"
QMP_PREFIX="$WORKDIR/qmp"
cleanup() {
    rm -rf "$WORKDIR"
}
trap cleanup EXIT INT TERM
mkdir -p "$IMG_DIR"
rm -f "$SERIAL"
mkfifo "${QMP_PREFIX}.in" "${QMP_PREFIX}.out"

gate_info "Booting $ARCH desktop for live lock/unlock status-strip + pixel verification"
python3 - "$GATE_ROOT" "$ARCH" "$EDEN_SYSROOT" "$IMG_DIR" "$SERIAL" "$QMP_PREFIX" "$GATE_OUT" "$METRICS_HDR" <<'PY'
import os, re, subprocess, sys, time

root, arch, sysroot_dir, img_dir, serial_log, qmp_prefix, gate_out, metrics_hdr = sys.argv[1:9]
sys.path.insert(0, os.path.join(root, "tools", "tests", "desktop-e2e"))
from qmp_driver import QMPDriver
from png_verify import FrameImage

with open(metrics_hdr, "r", encoding="utf-8") as f:
    m_h = re.search(r"#define\s+HM_MENUBAR_HEIGHT_PT\s+([0-9.]+)", f.read())
if not m_h:
    raise RuntimeError(f"HM_MENUBAR_HEIGHT_PT not found in {metrics_hdr}")
MENUBAR_H_PT = int(round(float(m_h.group(1))))

vm_env = os.environ.copy()
vm_env["EDEN_SYSROOT_ARM64"] = sysroot_dir
cmd = [
    "sh", os.path.join(root, "tools/qemu/eden-desktop.sh"),
    "--arch", arch,
    "--autologin",
    "--headless",
    "--preset", "1280x800",
    "--hidpi", "1",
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
        time.sleep(0.4)
    raise RuntimeError(f"Timed out waiting for serial pattern: {pattern}")

def parse_ready_file(text):
    kv = {}
    for tok in re.findall(r"([a-z_]+)=(-?[0-9]+(?:\.[0-9]+)?)", text):
        k, v = tok
        kv[k] = float(v) if "." in v else int(v)
    return kv

def verify_strip_image(img, ready_kv, label):
    scale = float(ready_kv.get("scale", 1.0))
    if scale < 1.0:
        scale = 1.0
    strip_h_pt = min(int(ready_kv.get("h", MENUBAR_H_PT)), MENUBAR_H_PT)
    bar_px = int(round(strip_h_pt * scale))
    sound_cx = int(ready_kv["sound_cx"])
    net_cx = int(ready_kv["net_cx"])
    theme_cx = int(ready_kv["theme_cx"])
    clock_cx = int(ready_kv["clock_cx"])

    # Sample local menubar background immediately to the left of the Sound icon
    bg_x0 = max(0, int(round((sound_cx - 32) * scale)))
    bg_x1 = max(bg_x0 + 4, int(round((sound_cx - 18) * scale)))
    bg_rgb = img.mean_rgb((bg_x0, 3, bg_x1, max(5, bar_px - 3)))

    slots = [
        ("sound", sound_cx, 26),
        ("wifi", net_cx, 26),
        ("appearance", theme_cx, 26),
        ("clock", clock_cx, 80),
    ]
    min_ink = int(10 * scale * scale)
    counts = {}
    missing = []
    for name, cx, width_pt in slots:
        x0 = max(0, int(round((cx - width_pt / 2.0) * scale)))
        x1 = min(img.width, int(round((cx + width_pt / 2.0) * scale)))
        ink = 0
        for y in range(2, min(img.height, bar_px - 2)):
            for x in range(x0, x1):
                r, g, b = img.pixel(x, y)
                if abs(r - bg_rgb[0]) + abs(g - bg_rgb[1]) + abs(b - bg_rgb[2]) >= 36:
                    ink += 1
        counts[name] = ink
        if ink < min_ink:
            missing.append(name)
    print(f"[{label}] bg={tuple(round(v, 1) for v in bg_rgb)} ink={counts} missing={missing}", flush=True)
    return missing, bg_rgb, slots, scale, bar_px

def paint_bare_clock_mutation(img, bg_rgb, slots, scale, bar_px):
    """Clone img and erase Sound/Wi-Fi/Appearance with bg_rgb, leaving only Clock."""
    buf = bytearray(img.rgb)
    br, bg_g, bb = int(round(bg_rgb[0])), int(round(bg_rgb[1])), int(round(bg_rgb[2]))
    for name, cx, width_pt in slots:
        if name == "clock":
            continue
        x0 = max(0, int(round((cx - width_pt / 2.0) * scale)))
        x1 = min(img.width, int(round((cx + width_pt / 2.0) * scale)))
        for y in range(0, min(img.height, bar_px)):
            for x in range(x0, x1):
                idx = (y * img.width + x) * 3
                buf[idx] = br
                buf[idx + 1] = bg_g
                buf[idx + 2] = bb
    return FrameImage(img.width, img.height, bytes(buf))

qmp = None
try:
    qmp = QMPDriver.connect_pipe(qmp_prefix)
    wait_serial(r"W6SKY .* create wid=\d+ bounds=0,\d+,800,\d+", timeout=90.0)
    time.sleep(3.5)

    # Pre-lock baseline screendump
    _, pre_lock_img = qmp.screendump(os.path.join(gate_out, f"p2-live-29-pre-lock-{arch}.png"))

    # Lock screen with Ctrl+Cmd+Q
    qmp.ctrl_cmd_q()
    time.sleep(4.0)

    # Unlock by typing password "edenpass" + Enter
    qmp.type_text("edenpass\n")
    time.sleep(2.0)
    _, post_unlock_0_img = qmp.screendump(os.path.join(gate_out, f"p2-live-29-post-unlock-0-{arch}.png"))
    time.sleep(3.0)
    _, post_unlock_1_img = qmp.screendump(os.path.join(gate_out, f"p2-live-29-post-unlock-1-{arch}.png"))

    # Focus Alacritty and dump logs, ready geometry, and .ips crash reports to /dev/console
    qmp.click(300, 400)
    time.sleep(0.6)
    mark = len(read_serial())
    qmp.type_text(
        'echo "SUILOG_BEGIN" >/dev/console; cat /tmp/systemuiserver.log >/dev/console; '
        'echo "SUILOG_END" >/dev/console; '
        'echo "SUIREADY_BEGIN" >/dev/console; cat /tmp/systemuiserver.ready >/dev/console; '
        'echo "SUIREADY_END" >/dev/console; '
        'echo "IPS_BEGIN" >/dev/console; ls /Library/Logs/DiagnosticReports/*.ips 2>/dev/null || true; '
        'echo "IPS_END" >/dev/console\n'
    )
    m_log, _ = wait_serial(r"SUILOG_BEGIN[\s\S]*?SUILOG_END", timeout=25.0, start_pos=mark)
    m_ready, _ = wait_serial(r"SUIREADY_BEGIN[\s\S]*?SUIREADY_END", timeout=15.0, start_pos=mark)
    m_ips, _ = wait_serial(r"IPS_BEGIN[\s\S]*?IPS_END", timeout=15.0, start_pos=mark)

    suilog = m_log.group(0)
    suiready = m_ready.group(0)
    ips_block = m_ips.group(0)

    if "SYSTEMUISERVER: ready" not in suilog:
        print(suilog[-2000:], flush=True)
        raise RuntimeError("Missing 'SYSTEMUISERVER: ready' in /tmp/systemuiserver.log")
    if "SYSTEMUISERVER: shielded for lock screen (kept strip alive" not in suilog:
        print(suilog[-2000:], flush=True)
        raise RuntimeError("Missing lock-shield keep-alive marker in /tmp/systemuiserver.log")
    if "SYSTEMUISERVER: restored top bar after unlock (rendered before order-above" not in suilog:
        print(suilog[-2000:], flush=True)
        raise RuntimeError("Missing unlock render-before-order-above marker in /tmp/systemuiserver.log")
    if "ordered out wid=" in suilog:
        print(suilog[-2000:], flush=True)
        raise RuntimeError("Regression: SystemUIServer still ordered out status strip on lock")

    ips_files = [ln.strip() for ln in ips_block.splitlines() if ln.strip().endswith(".ips")]
    if ips_files:
        raise RuntimeError(f"Found .ips crash report(s): {ips_files}")

    ca_proto_hdr = os.path.join(root, "CoreServices", "SkyLightServer", "CARenderProto.h")
    with open(ca_proto_hdr, "r", encoding="utf-8") as f:
        m_ca = re.search(r"#define\s+CA_MENUBAR_HEIGHT\s+([0-9]+)", f.read())
    if not m_ca:
        raise RuntimeError(f"CA_MENUBAR_HEIGHT not found in {ca_proto_hdr}")
    CA_MENUBAR_H = int(m_ca.group(1))

    ready_kv = parse_ready_file(suiready)
    for req_key in ("sound_cx", "net_cx", "theme_cx", "clock_cx", "cy", "h", "locked"):
        if req_key not in ready_kv:
            raise RuntimeError(f"Missing '{req_key}' in /tmp/systemuiserver.ready: {suiready}")
    if int(ready_kv["locked"]) != 0:
        raise RuntimeError(f"Expected locked=0 after unlock, got {ready_kv['locked']}")
    if int(ready_kv["h"]) != CA_MENUBAR_H or int(ready_kv["h"]) > MENUBAR_H_PT:
        raise RuntimeError(
            f"Status strip height {ready_kv['h']} inconsistent with CA_MENUBAR_HEIGHT ({CA_MENUBAR_H}) / HM_MENUBAR_HEIGHT_PT ({MENUBAR_H_PT})"
        )

    # Verify framebuffer pixels on pre-lock baseline and both post-unlock frames
    miss_pre, _, _, _, _ = verify_strip_image(pre_lock_img, ready_kv, "pre-lock")
    if miss_pre:
        raise RuntimeError(f"Pre-lock baseline missing status-strip icon(s): {miss_pre}")

    miss_post0, _, _, _, _ = verify_strip_image(post_unlock_0_img, ready_kv, "post-unlock-0 (+2s)")
    if miss_post0:
        raise RuntimeError(f"Immediate post-unlock frame missing status-strip icon(s): {miss_post0}")

    miss_post1, bg_rgb, slots, scale, bar_px = verify_strip_image(post_unlock_1_img, ready_kv, "post-unlock-1 (+5s)")
    if miss_post1:
        raise RuntimeError(f"Settled post-unlock frame missing status-strip icon(s): {miss_post1}")

    # Negative live-frame self-test: erase Sound/Wi-Fi/Appearance -> detector MUST fail
    bare_clock_img = paint_bare_clock_mutation(post_unlock_1_img, bg_rgb, slots, scale, bar_px)
    miss_neg, _, _, _, _ = verify_strip_image(bare_clock_img, ready_kv, "negative-bare-clock")
    if set(miss_neg) != {"sound", "wifi", "appearance"}:
        raise RuntimeError(
            f"Negative bare-clock detector failed: expected sound/wifi/appearance missing, got {miss_neg}"
        )
    print("LIVE PIXEL VERIFICATION PASSED: pre-lock, post-unlock (+2s, +5s), and negative bare-clock detector", flush=True)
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
PY

gate_assert_serial_clean "$SERIAL"
echo "PASS: P2-LIVE-29-UNLOCK-STRIP ($ARCH live lock/unlock + screendump pixel check verified, FAILS=0)"
