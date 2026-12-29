#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-SKYLIGHT-pointer-pos-gate.sh -- Issue #358 live arm64 gate: two programs,
# one moves the pointer and one reads it back through SLS, CGEvent, NSEvent
# and CGGetLastMouseDelta, at 1x and 2x, including clamping and disassociation.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "SKYLIGHT-pointer-pos" "$@"
if [ "$GATE_ARCH_MODE" != "arm64" ] && [ "$GATE_HOST_ONLY" -eq 0 ]; then
    gate_die "issue #358 live gate supports --arch arm64 only"
fi

MOVER_SRC="$GATE_ROOT/tools/tests/HB-SKYLIGHT-pointer-mover.m"
READER_SRC="$GATE_ROOT/tools/tests/HB-SKYLIGHT-pointer-reader.m"
OUTDIR="$GATE_OUT"
mkdir -p "$OUTDIR"
MOVER_BIN="$OUTDIR/pointer-mover"
READER_BIN="$OUTDIR/pointer-reader"
HOST_SDK=$(xcrun --show-sdk-path)

xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-exceptions \
    -framework AppKit -framework Foundation -framework CoreGraphics -framework IOKit \
    "$MOVER_SRC" -o "$MOVER_BIN"
xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
    -O2 -Wall -Wextra -fobjc-exceptions \
    -framework AppKit -framework Foundation -framework CoreGraphics \
    "$READER_SRC" -o "$READER_BIN"
gate_verify_bin arm64 "$MOVER_BIN"
gate_verify_bin arm64 "$READER_BIN"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only probe build PASS"
    exit 0
fi

run_scale() {
    scale="$1"
    size="1280x800"
    [ "$scale" = 2 ] && size="2560x1600"
    img="$OUTDIR/img$scale"
    rm -rf "$img"
    (
        export GATE_VM_SIZE="$size" GATE_VM_HIDPI="$scale"
        gate_vm_image "$img" \
            "$MOVER_BIN:/usr/local/bin/pointer-mover" \
            "$READER_BIN:/usr/local/bin/pointer-reader"
    )
    gate_info "[arm64] Pointer position at ${scale}x"
    EDEN_QEMU_REL_MOUSE=1 /usr/bin/python3 - "$GATE_ROOT" "$img" "$OUTDIR/run$scale" "$scale" <<'PY'
import re
import sys
import time
from pathlib import Path

root, img, out, scale = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]), int(sys.argv[4])
sys.path.insert(0, str(root / "tools/tests/lib"))
sys.path.insert(0, str(root / "tools/tests/desktop-e2e"))
from eden_vm import EdenVM

out.mkdir(parents=True, exist_ok=True)

def parse_reader(text):
    d = {}
    for line in text.splitlines():
        parts = line.split()
        if not parts:
            continue
        key = parts[0]
        if key in ("DISPLAY", "SLS", "CGEVENT", "NSEVENT", "LASTDELTA"):
            for p in parts[1:]:
                if "=" in p:
                    k, v = p.split("=", 1)
                    try:
                        d[f"{key}_{k}"] = float(v)
                    except ValueError:
                        d[f"{key}_{k}"] = v
    return d

def read(vm):
    rc, text = vm.run("/usr/local/bin/pointer-reader 2>/dev/null")
    if rc != 0:
        raise RuntimeError(f"reader rc={rc}: {text}")
    return parse_reader(text), text

def move(vm, api, x, y):
    rc, text = vm.run(f"/usr/local/bin/pointer-mover warp {api} {x} {y} 2>/dev/null")
    return rc == 0, text.strip()

def near(a, b, tol=0.05):
    return abs(float(a) - float(b)) <= tol

def pos_ok(d, x, y, tol=0.05):
    return (near(d.get("SLS_x", -999), x, tol) and near(d.get("SLS_y", -999), y, tol) and
            near(d.get("CGEVENT_x", -999), x, tol) and near(d.get("CGEVENT_y", -999), y, tol) and
            near(d.get("NSEVENT_x", -999), x, tol) and
            near(d.get("NSEVENT_y", -999), d["DISPLAY_h"] - y, tol))

with EdenVM(img, str(out)) as vm:
    d, text = read(vm)
    w = d["DISPLAY_w"]
    h = d["DISPLAY_h"]
    vm.check("f" + str(scale) + "-initial-read", True, text.replace("\n", " | "))

    # All four ways of moving the pointer must be seen by every reader.
    for api, x, y in (("sls", 320, 240), ("cg", 360, 260),
                      ("display", 400, 280), ("iohid", 440, 300)):
        ok, mtext = move(vm, api, x, y)
        d, rtext = read(vm)
        vm.check(f"{scale}x-move-{api}", ok and pos_ok(d, x, y),
                 f"{mtext} | {rtext.replace(chr(10), ' | ')}")

    # Points outside the display are clamped.
    move(vm, "cg", -50, -50)
    d, rtext = read(vm)
    vm.check(f"{scale}x-clamp-min", pos_ok(d, 0, 0), rtext.replace("\n", " | "))
    move(vm, "cg", w + 100, h + 100)
    d, rtext = read(vm)
    in_w = d["SLS_x"] > w - 2.0 and d["SLS_x"] <= w and near(d["SLS_x"], d["CGEVENT_x"])
    in_h = d["SLS_y"] > h - 2.0 and d["SLS_y"] <= h and near(d["SLS_y"], d["CGEVENT_y"])
    vm.check(f"{scale}x-clamp-max", in_w and in_h, rtext.replace("\n", " | "))

    # Disassociated motion reports deltas without moving the pointer.
    move(vm, "cg", 400, 300)
    rc, atext = vm.run("/usr/local/bin/pointer-mover assoc cg 0 2>/dev/null")
    vm.check(f"{scale}x-assoc-off", rc == 0, atext)
    time.sleep(0.1)
    vm.qmp.send_events([
        {"type": "rel", "data": {"axis": "x", "value": 20}},
        {"type": "rel", "data": {"axis": "y", "value": 8}},
    ])
    time.sleep(0.25)
    d, rtext = read(vm)
    delta_x = round(20 / scale)
    delta_y = round(8 / scale)
    vm.check(f"{scale}x-disassociated-stays", pos_ok(d, 400, 300), rtext.replace("\n", " | "))
    vm.check(f"{scale}x-disassociated-delta",
             int(round(d.get("LASTDELTA_x", -999))) == delta_x and
             int(round(d.get("LASTDELTA_y", -999))) == delta_y,
             f"want {delta_x},{delta_y} | {rtext.replace(chr(10), ' | ')}")

    # Reassociating must not apply the disassociated motion; the next physical
    # relative motion continues from the anchor.
    rc, atext = vm.run("/usr/local/bin/pointer-mover assoc cg 1 2>/dev/null")
    vm.check(f"{scale}x-assoc-on", rc == 0, atext)
    time.sleep(0.1)
    vm.qmp.send_events([
        {"type": "rel", "data": {"axis": "x", "value": 10 * scale}},
        {"type": "rel", "data": {"axis": "y", "value": 6 * scale}},
    ])
    time.sleep(0.25)
    d, rtext = read(vm)
    vm.check(f"{scale}x-relative-after-associate", pos_ok(d, 410, 306),
             rtext.replace("\n", " | "))

    # Warp, then physical relative motion continues from the new place.
    move(vm, "cg", 200, 150)
    time.sleep(0.1)
    vm.qmp.send_events([
        {"type": "rel", "data": {"axis": "x", "value": 10 * scale}},
        {"type": "rel", "data": {"axis": "y", "value": 6 * scale}},
    ])
    time.sleep(0.25)
    d, rtext = read(vm)
    vm.check(f"{scale}x-relative-after-warp", pos_ok(d, 210, 156),
             rtext.replace("\n", " | "))

    # Absolute device: settle at the warped place, then move from there.
    vm.qmp.move_abs(500, 320, sw=w, sh=h)
    time.sleep(0.2)
    move(vm, "cg", 200, 150)
    time.sleep(0.1)
    vm.qmp.move_abs(200, 150, sw=w, sh=h)
    time.sleep(0.2)
    d, rtext = read(vm)
    vm.check(f"{scale}x-absolute-after-warp-sync", pos_ok(d, 200, 150, tol=2.0),
             rtext.replace("\n", " | "))
    vm.qmp.move_abs(260, 190, sw=w, sh=h)
    time.sleep(0.2)
    d, rtext = read(vm)
    vm.check(f"{scale}x-absolute-after-warp-move", pos_ok(d, 260, 190, tol=2.0),
             rtext.replace("\n", " | "))

    rc, btext = vm.run("/usr/local/bin/pointer-reader bench 1000 2>/dev/null")
    vm.check(f"{scale}x-bench", rc == 0, btext.replace("\n", " | "))
    rc = vm.finish()
    if rc != 0:
        sys.exit(rc)
PY
}

status=0
run_scale 1 || status=1
run_scale 2 || status=1
if [ "$status" -ne 0 ]; then
    gate_die "HB-SKYLIGHT-pointer-pos FAIL"
fi
gate_info "HB-SKYLIGHT-pointer-pos PASS"
