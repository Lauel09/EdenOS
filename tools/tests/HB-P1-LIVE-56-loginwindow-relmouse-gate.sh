#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-56-loginwindow-relmouse-gate.sh -- Host unit test + live arm64 HVF
# verification that loginwindow tracks relative mouse motion (virtio-mouse-pci)
# at 2x Retina without corner jumps, highlights the submit button on hover, and
# authenticates via relative-mouse click on the submit arrow button.
#
# Usage: HB-P1-LIVE-56-loginwindow-relmouse-gate.sh [--arch arm64] [--scale 1|2]
set -eu
# Probe Homebrew prefix portably without hardcoding /opt/homebrew
_BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$_BREW_PREFIX" ] && command -v brew >/dev/null 2>&1; then
    _BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
elif [ -z "$_BREW_PREFIX" ] && [ -x /opt/homebrew/bin/brew ]; then # probe
    _BREW_PREFIX=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
fi
export PATH="${_BREW_PREFIX:+$_BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/../build" && pwd -P)}"
COORD="${EDEN_COORD_DIR:-$ROOT/../coord}"
ARCH="arm64"
SCALE=2

die() { echo "HB-P1-LIVE-56 FAIL: $*" >&2; exit 1; }

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) [ "${2:-}" = arm64 ] || die "live gates run on arm64 only (AGENTS.md)"; shift 2 ;;
        --scale) SCALE="$2"; shift 2 ;;
        *) die "unknown option $1" ;;
    esac
done
[ "$SCALE" = 1 ] || [ "$SCALE" = 2 ] || die "--scale must be 1 or 2"

cd "$ROOT"
mkdir -p "$COORD" "$BUILD/evidence"

echo "=== [1/3] Host unit test (before-fix failure / after-fix pass) ==="
UNIT_SRC="$ROOT/tools/tests/unittests/hid/p1_live56_relmouse_test.c"
T=$(mktemp -d /tmp/eden-p1-live56.XXXXXX)
SLOT="" QPID=""

cleanup() {
    [ -z "$QPID" ] || { kill "$QPID" 2>/dev/null || true; wait "$QPID" 2>/dev/null || true; }
    [ -z "$SLOT" ] || rm -rf "${COORD:?}/bootslot.${SLOT:?}"
    rm -rf "${T:?}"
}
trap cleanup EXIT
trap 'exit 130' INT TERM HUP

clang -std=c17 -Wall -Wextra -Werror -fsanitize=address,undefined -O1 \
    -I"$ROOT/include" "$UNIT_SRC" -lm -o "$T/p1_live56_relmouse_test"
"$T/p1_live56_relmouse_test"

echo "=== [2/3] Preparing login-screen ${ARCH} image (scale=${SCALE}x, virtio-mouse-pci) ==="
SYS="${EDEN_SYSROOT_ARM64:-${EDEN_SYSROOT:-$BUILD/sysroot-$ARCH}}"
[ -f "$SYS/System/Library/CoreServices/loginwindow" ] || die "missing ${ARCH} loginwindow in $SYS"
IMG="$T/img"
RES=2560x1600
[ "$SCALE" = 2 ] || RES=1280x800

EDEN_SYSROOT_ARM64="$SYS" EDEN_QEMU_REL_MOUSE=1 \
    sh "$ROOT/tools/qemu/eden-desktop.sh" --arch arm64 --interactive --headless \
    --preset "$RES" --hidpi "$SCALE" --img-dir "$IMG" --prepare-img \
    > "$T/prepare.log" 2>&1 || { tail -n 15 "$T/prepare.log"; die "prepare-img failed"; }

n=0
while [ -z "$SLOT" ]; do
    for i in ${BOOT_SLOTS:-1 2}; do
        if mkdir "$COORD/bootslot.$i" 2>/dev/null; then
            SLOT=$i
            break
        fi
    done
    [ -z "$SLOT" ] || break
    n=$((n + 1))
    [ $n -lt 300 ] || die "no free boot slot"
    sleep 2
done
echo "p1-live-56 $$ boot" > "$COORD/bootslot.$SLOT/owner"

echo "=== [3/3] Booting arm64 HVF loginwindow with EDEN_QEMU_REL_MOUSE=1 ==="
mkfifo "$T/qmp.in" "$T/qmp.out"
(
    trap - EXIT
    export EDEN_SYSROOT_ARM64="$SYS" EDEN_QEMU_REL_MOUSE=1 EDEN_QEMU_HOLD_ON_RESET=1
    exec sh "$ROOT/tools/qemu/eden-desktop.sh" --arch arm64 --interactive --headless --reuse-img \
        --no-net --preset "$RES" --hidpi "$SCALE" --img-dir "$IMG" \
        --qmp "pipe:$T/qmp" --serial-log "$T/serial.log"
) > "$T/qemu.log" 2>&1 </dev/null &
QPID=$!

timeout 300 python3 - "$ROOT" "$T/qmp" "$T/serial.log" "$SCALE" "$T" << 'PYEOF'
import os
import re
import sys
import time
from pathlib import Path

root, qmp_pipe, ser_path, scale_s, shots_dir = sys.argv[1:6]
scale = int(scale_s)
sys.path.insert(0, os.path.join(root, "tools/tests/desktop-e2e"))
from qmp_driver import CRASH_PATTERNS, PANIC_PATTERNS, QMPDriver  # noqa: E402

def wait_serial(pattern, start=0, timeout=180.0):
    rx = re.compile(pattern)
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if os.path.exists(ser_path):
            txt = Path(ser_path).read_text(errors="replace")
            for p in PANIC_PATTERNS:
                if p in txt:
                    raise RuntimeError(f"guest panic detected: {p}")
            m = rx.search(txt[start:])
            if m:
                return m, start + m.end()
        time.sleep(0.2)
    raise RuntimeError(f"timeout waiting for: {pattern}")

def frame_bytes(q, w_pt, h_pt, sc, path):
    q.execute("screendump", {"filename": str(path)})
    data = Path(path).read_bytes()
    n = w_pt * h_pt * sc * sc * 3
    if len(data) < n:
        raise RuntimeError(f"short screendump {len(data)} < {n}")
    return data[len(data) - n:]

def crop(buf, w_pt, sc, box, step=2):
    row = w_pt * sc * 3
    x0, y0, x1, y1 = (int(v * sc) for v in box)
    return b"".join(buf[y * row + x0 * 3:y * row + x1 * 3] for y in range(y0, y1, step))

def move_rel(q, dx, dy):
    q.execute("input-send-event", {"events": [
        {"type": "rel", "data": {"axis": "x", "value": int(dx)}},
        {"type": "rel", "data": {"axis": "y", "value": int(dy)}},
    ]})
    time.sleep(0.015)

def send_key(q, qcode):
    q.execute("input-send-event", {"events": [
        {"type": "key", "data": {"down": True, "key": {"type": "qcode", "data": qcode}}}
    ]})
    time.sleep(0.08)
    q.execute("input-send-event", {"events": [
        {"type": "key", "data": {"down": False, "key": {"type": "qcode", "data": qcode}}}
    ]})
    time.sleep(0.08)

q = QMPDriver.connect_pipe(qmp_pipe)
m, pos = wait_serial(
    r"LOGINWINDOW: login screen ready user=\S+ rect=\(0,0 (\d+)x(\d+) @(\d+)x\) btn=\((\d+),(\d+)\)",
    0, 180.0,
)
disp_w, disp_h, guest_scale = int(m.group(1)), int(m.group(2)), int(m.group(3))
btn_x, btn_y = int(m.group(4)), int(m.group(5))
print(f"LOGINWINDOW ready: {disp_w}x{disp_h} @{guest_scale}x submit_btn=({btn_x},{btn_y})", flush=True)
if guest_scale != scale:
    raise RuntimeError(f"expected scale {scale}x, got {guest_scale}x")

time.sleep(1.0)
# 1. Park cursor at known point (200, 160) via absolute tablet event, capture idle button region.
park_x, park_y = 200, 160
q.move_abs(park_x, park_y)
time.sleep(0.4)
btn_box = (max(0, btn_x - 24), max(0, btn_y - 24), min(disp_w, btn_x + 24), min(disp_h, btn_y + 24))
f_before = frame_bytes(q, disp_w, disp_h, scale, os.path.join(shots_dir, "login-before.ppm"))
btn_idle = crop(f_before, disp_w, scale, btn_box)

# 2. Move from park to submit button using ONLY relative mouse deltas, including 1px steps
#    (1, 0) and (0, 1) that triggered the P1-LIVE-56 corner-jump bug.
dx_total = (btn_x - park_x) * scale
dy_total = (btn_y - park_y) * scale
# Reserve final 12x1px steps on X and 12x1px steps on Y to explicitly exercise (1,0) & (0,1).
tail_x = min(12, abs(dx_total)) * (1 if dx_total >= 0 else -1)
tail_y = min(12, abs(dy_total)) * (1 if dy_total >= 0 else -1)
bulk_x = dx_total - tail_x
bulk_y = dy_total - tail_y
steps = 40
for i in range(steps):
    sx = bulk_x * (i + 1) // steps - bulk_x * i // steps
    sy = bulk_y * (i + 1) // steps - bulk_y * i // steps
    move_rel(q, sx, sy)
for _ in range(abs(tail_x)):
    move_rel(q, 1 if tail_x > 0 else -1, 0)
for _ in range(abs(tail_y)):
    move_rel(q, 0, 1 if tail_y > 0 else -1)
time.sleep(0.5)

f_hover = frame_bytes(q, disp_w, disp_h, scale, os.path.join(shots_dir, "login-hover.ppm"))
btn_hovered = crop(f_hover, disp_w, scale, btn_box)
hover_changed = (btn_hovered != btn_idle)
print(f"CHECK loginwindow-relmouse-hover@{scale}x: {'PASS' if hover_changed else 'FAIL'}", flush=True)
if not hover_changed:
    raise RuntimeError("submit button did not visually highlight under relative-mouse hover")

# 3. Type password via keyboard (NO Return) and click submit arrow button with relative mouse.
for ch in "edenpass":
    send_key(q, ch)
time.sleep(0.3)
q.button("left", True)
time.sleep(0.08)
q.button("left", False)

m_auth, pos = wait_serial(r"LOGINWINDOW: authenticated user=", pos, 30.0)
print(f"CHECK loginwindow-relmouse-submit-click@{scale}x: PASS", flush=True)
wait_serial(r"LOGINWINDOW: desktop session ready", pos, 45.0)
print(f"CHECK loginwindow-session-ready@{scale}x: PASS", flush=True)

txt = Path(ser_path).read_text(errors="replace")
bad = [p for p in PANIC_PATTERNS + CRASH_PATTERNS if p in txt]
if bad:
    raise RuntimeError(f"crash/panic patterns found: {bad}")
print(f"CHECK loginwindow-no-crash@{scale}x: PASS", flush=True)
PYEOF

echo "HB-P1-LIVE-56-LOGINWINDOW-RELMOUSE: PASS"
