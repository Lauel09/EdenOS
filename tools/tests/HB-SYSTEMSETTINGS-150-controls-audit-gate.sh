#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# #150: finish the System Settings control audit.  Builds Settings from the
# working tree, checks the headless smoke audit as a non-root host user, then
# boots the arm64 desktop and inspects the Users & Login pane running as user
# eden over cross-process accessibility: privileged controls are disabled,
# captioned and inert.
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"
gate_init "SYSTEMSETTINGS-150-CONTROLS-AUDIT" "$@"

SS_DIR="$GATE_ROOT/CoreServices/SystemSettings"
PROBE_SRC="$SCRIPT_DIR/HB-SYSTEMSETTINGS-150-controls-probe.m"
STAGE_OUT="$GATE_OUT/host-build"

run_host() {
    gate_info "[host] building and auditing System Settings controls"
    rm -rf "$STAGE_OUT"
    mkdir -p "$STAGE_OUT"
    make -C "$SS_DIR" wallpapers all OUT_DIR="$STAGE_OUT" > "$GATE_OUT/host-build.log" 2>&1 || {
        tail -n 40 "$GATE_OUT/host-build.log" >&2
        gate_die "host build failed"
    }
    host_app="$STAGE_OUT/arm64/System Settings.app/Contents/MacOS/System Settings"
    [ -x "$host_app" ] || gate_die "host System Settings binary missing"
    EDEN_WALLPAPERS_DIR="$GATE_ROOT/Resources/Wallpapers" \
        "$host_app" --smoke-test-headless > "$GATE_OUT/host-smoke.log" 2>&1 || {
            tail -n 40 "$GATE_OUT/host-smoke.log" >&2
            gate_die "host smoke test failed"
        }
    grep -q '^SS_GUI_SMOKE_CONTROLS_AUDIT=PASS root=0 ' "$GATE_OUT/host-smoke.log" || {
        grep 'CONTROLS_AUDIT\|RESULT' "$GATE_OUT/host-smoke.log" >&2 || true
        gate_die "host non-root control audit failed"
    }
    grep -q '^SS_GUI_SMOKE_RAPID_THEME=PASS ' "$GATE_OUT/host-smoke.log" ||
        gate_die "host rapid theme regression check missing"
    grep -q '^SS_GUI_SMOKE_ZOOM_PRESERVE=PASS ' "$GATE_OUT/host-smoke.log" ||
        gate_die "host zoom preserve regression check missing"
    grep -q '^SS_GUI_SMOKE_RESULT=PASS FAILS=0$' "$GATE_OUT/host-smoke.log" ||
        gate_die "host smoke test reported failures"
    echo "PASS [host] Users privileged controls disabled for non-root"
}

run_host

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    exit 0
fi

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) echo "PASS [compile-only] arm64 HVF gate"; exit 0 ;;
esac

OUTDIR="$GATE_OUT/arm64"
rm -rf "$OUTDIR"
mkdir -p "$OUTDIR"

gate_info "[arm64] Building and staging System Settings"
make -C "$SS_DIR" stage-arm64 > "$OUTDIR/stage.log" 2>&1 || {
    tail -n 40 "$OUTDIR/stage.log" >&2
    gate_die "arm64 staging failed"
}

gate_info "[arm64] Building the cross-process accessibility controls probe"
"$GATE_TC/usr/bin/clang" --target=aarch64-apple-darwin19 -mmacosx-version-min=10.15 \
    --sysroot="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
    -isysroot "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
    -F"$GATE_BUILD/sysroot-arm64/System/Library/Frameworks" \
    -F"$GATE_BUILD/sysroot-arm64/System/Library/PrivateFrameworks" \
    -F"$GATE_BUILD/sysroot-arm64/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks" \
    -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/Frameworks/ApplicationServices" \
    -L"$GATE_BUILD/sysroot-arm64/usr/lib" \
    -fobjc-exceptions -O2 -Wall -Wextra \
    -o "$OUTDIR/HB-SYSTEMSETTINGS-150-controls-probe" "$PROBE_SRC" \
    -framework CoreFoundation -framework Foundation -framework ApplicationServices \
    -framework HIServices -lobjc > "$OUTDIR/probe-build.log" 2>&1 || {
        tail -n 40 "$OUTDIR/probe-build.log" >&2
        gate_die "accessibility probe build failed"
    }
gate_verify_bin arm64 "$OUTDIR/HB-SYSTEMSETTINGS-150-controls-probe"

gate_info "[arm64] Preparing the desktop image"
gate_vm_image "$OUTDIR/img" \
    "$OUTDIR/HB-SYSTEMSETTINGS-150-controls-probe:/usr/local/bin/HB-SYSTEMSETTINGS-150-controls-probe"

/usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUTDIR" <<'PY' || gate_die "live control audit failed; see $OUTDIR"
import re
import sys
import time

lib, out_dir = sys.argv[1:3]
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

with EdenVM(f"{out_dir}/img", out_dir) as vm:
    vm.run("killall -9 alacritty 2>/dev/null; echo ok")
    q = vm.qmp

    def click(x, y, delay=0.4):
        q.click(x, y, sw=1280, sh=800)
        time.sleep(delay)

    click(603, 755, 2.5)  # Dock: System Settings
    time.sleep(0.8)
    ps = vm.run("ps -axo user,pid,comm | grep 'System Settings' | grep -v grep")[1]
    line = next((ln for ln in ps.splitlines() if "System Settings" in ln), "")
    parts = line.split(None, 2)
    user = parts[0] if len(parts) >= 3 else ""
    pid = parts[1] if len(parts) >= 3 else "0"
    vm.check("settings_runs_as_eden", user == "eden" and pid.isdigit(), f"line={line!r}")

    click(373, 590, 1.2)  # Users & Login tile
    time.sleep(0.8)
    vm.screenshot("users-disabled-controls.png")
    rc, text = vm.run(f"/usr/local/bin/HB-SYSTEMSETTINGS-150-controls-probe {pid} 2>&1", 20)
    vm.check("ax_users_controls", rc == 0 and "HB150-PROBE: PASS" in text, text)
    vm.check("ax_disabled_button", "button_found=1 button_enabled=0" in text, text)
    vm.check("ax_disabled_switch", "switch_found=1 switch_enabled=0" in text, text)
    vm.check("ax_admin_captions", bool(re.search(r"captions=[2-9]", text)), text)
    vm.check("ax_button_inert", "press_safe=1" in text, text)
    vm.screenshot("users-after-press.png")

sys.exit(vm.finish())
PY

gate_info "HB-SYSTEMSETTINGS-150-CONTROLS-AUDIT-PASS"
