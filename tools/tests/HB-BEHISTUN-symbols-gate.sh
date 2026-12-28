#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-BEHISTUN-symbols-gate.sh
# Issue #183: macOS-vs-EdenOS differential parity for the Behistun symbol set
# added to OpenDirectory, CoreMIDI, CoreServices/LaunchServices/Metadata,
# CoreGraphics, OpenGL, Carbon, SystemConfiguration, AudioToolbox and
# ApplicationServices (Process Manager + SpeechSynthesis).
#
# Usage:
#   sh tools/tests/HB-BEHISTUN-symbols-gate.sh --arch arm64 [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-BEHISTUN-ISSUE-183-SYMBOLS"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "BEHISTUN-ISSUE-183-SYMBOLS" "$@"

HOST_SDK=$(xcrun --show-sdk-path)
FRAMEWORKS="opendirectory coremidi coreservices coregraphics opengl carbon systemconfiguration audiotoolbox applicationservices"
EDEN_TESTS="speech_test carbon_help_test ae_suspend_test coremidi_test spotlight_test fsvol_test opengl_test cg_bpp_test cgevent_test pm_fail_test"
EDEN_HIDSHOW=hidshow_test

probe_src() {
    case "$1" in
        opendirectory)    echo "tools/tests/apitests/opendirectory/behistun_od_api_test.m" ;;
        coremidi)         echo "tools/tests/apitests/coremidi/behistun_coremidi_api_test.c" ;;
        coreservices)     echo "tools/tests/apitests/coreservices/behistun_coreservices_api_test.c" ;;
        coregraphics)     echo "tools/tests/apitests/coregraphics/behistun_coregraphics_api_test.c" ;;
        opengl)           echo "tools/tests/apitests/opengl/behistun_opengl_api_test.c" ;;
        carbon)           echo "tools/tests/apitests/carbon/behistun_carbon_api_test.c" ;;
        systemconfiguration) echo "tools/tests/apitests/systemconfiguration/behistun_sysconfig_api_test.c" ;;
        audiotoolbox)     echo "tools/tests/apitests/audiotoolbox/behistun_audioservices_api_test.c" ;;
        applicationservices) echo "tools/tests/apitests/applicationservices/behistun_appservices_api_test.c" ;;
    esac
}

compile_probe() {
    _fw="$1"
    _src="$GATE_ROOT/$(probe_src "$_fw")"
    _out="$GATE_OUT/host-$_fw"
    [ -f "$_src" ] || gate_die "Missing probe source: $_src"
    case "$_fw" in
        opendirectory)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -fobjc-arc -framework Foundation -framework OpenDirectory "$_src" -o "$_out" ;;
        coremidi)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -framework CoreMIDI -framework CoreFoundation "$_src" -o "$_out" ;;
        coreservices)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -framework CoreServices -framework CoreFoundation "$_src" -o "$_out" ;;
        coregraphics)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -framework ApplicationServices -framework CoreGraphics \
                -framework CoreFoundation "$_src" -o "$_out" ;;
        opengl)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -framework OpenGL -framework CoreFoundation "$_src" -o "$_out" ;;
        carbon)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -framework Carbon -framework ApplicationServices \
                -framework CoreServices -framework CoreFoundation "$_src" -o "$_out" ;;
        systemconfiguration)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -framework SystemConfiguration -framework CoreFoundation "$_src" -o "$_out" ;;
        audiotoolbox)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -framework AudioToolbox -framework CoreFoundation "$_src" -o "$_out" ;;
        applicationservices)
            xcrun clang -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
                -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
                -framework ApplicationServices -framework CoreFoundation "$_src" -o "$_out" ;;
    esac
}

gate_info "Running host macOS ground-truth probes"
for _fw in $FRAMEWORKS; do
    compile_probe "$_fw"
    "$GATE_OUT/host-$_fw" > "$GATE_OUT/host-$_fw.out" 2> "$GATE_OUT/host-$_fw.err" || \
        gate_die "Host probe $_fw failed; see $GATE_OUT/host-$_fw.err"
    grep -q '^FAILS=0$' "$GATE_OUT/host-$_fw.out" || \
        gate_die "Host probe $_fw missing FAILS=0"
    grep -q '^BEHISTUN-ISSUE183-' "$GATE_OUT/host-$_fw.out" || \
        gate_die "Host probe $_fw missing DONE marker"
    gate_info "host oracle $_fw: $(grep -c '^CHECK ' "$GATE_OUT/host-$_fw.out") checks"
done

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

for _a in $GATE_ARCHES; do
    [ "$_a" = "arm64" ] || gate_die "arm64 HVF only: refusing to boot non-arm64 VM ($_a)"
done

OUTDIR="$GATE_OUT/arm64"
SYSROOT="${EDEN_SYSROOT_ARM64:-$GATE_BUILD/sysroot-arm64}"
EDEN_SDK="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
[ -d "$EDEN_SDK" ] || EDEN_SDK="$GATE_BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
[ -d "$EDEN_SDK" ] || gate_die "Missing arm64 Eden SDK: $EDEN_SDK"
rm -rf "$OUTDIR"
mkdir -p "$OUTDIR/eden-bin"

gate_info "[arm64] Verifying modified framework binaries and probes"
for _rel in \
    System/Library/Frameworks/OpenDirectory.framework/Versions/A/OpenDirectory \
    System/Library/Frameworks/CoreMIDI.framework/Versions/A/CoreMIDI \
    System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices \
    System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices \
    System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics \
    System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL \
    System/Library/Frameworks/Carbon.framework/Versions/A/Carbon \
    System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration \
    System/Library/Frameworks/AudioToolbox.framework/Versions/A/AudioToolbox \
    System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices \
    System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/HIServices.framework/Versions/A/HIServices \
    System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/SpeechSynthesis.framework/Versions/A/SpeechSynthesis; do
    gate_verify_bin arm64 "$SYSROOT/$_rel"
done
for _fw in $FRAMEWORKS; do
    gate_verify_bin arm64 "$GATE_OUT/host-$_fw"
done

# Build each Eden-only unit test against the EdenOS arm64 sysroot.
build_eden_tests() {
    for _name in $EDEN_TESTS $EDEN_HIDSHOW; do
        _src="$GATE_ROOT/tools/tests/unittests/behistun/$_name.c"
        _out="$OUTDIR/eden-bin/$_name"
        [ -f "$_src" ] || gate_die "Missing Eden test source: $_src"
        case "$_name" in
            speech_test)        _fwflags="-framework ApplicationServices -framework CoreFoundation" ;;

            carbon_help_test)   _fwflags="-framework Carbon -framework CoreServices -framework CoreFoundation" ;;
            ae_suspend_test)    _fwflags="-framework Carbon -framework CoreServices -framework CoreFoundation -lpthread" ;;
            coremidi_test)      _fwflags="-framework CoreMIDI -framework CoreFoundation -lpthread" ;;
            spotlight_test)     _fwflags="-framework CoreServices -framework CoreFoundation" ;;
            fsvol_test)         _fwflags="-framework CoreServices -framework CoreFoundation" ;;
            opengl_test)        _fwflags="-framework OpenGL -framework CoreFoundation" ;;
            cg_bpp_test)        _fwflags="-framework CoreGraphics -framework CoreFoundation" ;;
            cgevent_test)       _fwflags="-framework CoreGraphics -framework CoreFoundation" ;;
            pm_fail_test)       _fwflags="-framework HIServices -framework CoreFoundation" ;;
            hidshow_test)       _fwflags="-framework HIServices -framework SkyLight -framework IOSurface -framework CoreGraphics -framework CoreFoundation" ;;
            *) gate_die "Unknown Eden test: $_name" ;;
        esac
        unset MACOSX_DEPLOYMENT_TARGET
        # shellcheck disable=SC2086
        "$GATE_TC/usr/bin/clang" -arch arm64 --target=aarch64-apple-darwin \
            -O2 -Wall -Wextra -Wno-deprecated-declarations -Wno-nonnull \
            -Wno-nullability-completeness -Wno-incompatible-sysroot \
            --sysroot="$EDEN_SDK" -mmacosx-version-min=10.15 \
            --ld-path="$GATE_TC/usr/bin/ld64" \
            -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
            -I"$GATE_ROOT/CoreServices/SkyLightServer" \
            -isystem "$SYSROOT/usr/include" \
            -L"$EDEN_SDK/usr/lib/system" -L"$SYSROOT/usr/lib" \
            -F"$SYSROOT/System/Library/Frameworks" \
            -F"$SYSROOT/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks" \
            -F"$SYSROOT/System/Library/PrivateFrameworks" \
            "$_src" $_fwflags -o "$_out" || gate_die "Failed to compile Eden test: $_name"
        chmod 755 "$_out"
        gate_verify_bin arm64 "$_out"
    done
}

build_eden_tests

IMAGE_ARGS=""
for _fw in $FRAMEWORKS; do
    IMAGE_ARGS="$IMAGE_ARGS $GATE_OUT/host-$_fw:/usr/local/bin/behistun183-$_fw"
done
for _name in $EDEN_TESTS $EDEN_HIDSHOW; do
    IMAGE_ARGS="$IMAGE_ARGS $OUTDIR/eden-bin/$_name:/usr/local/bin/behistun183-eden-$_name"
done
gate_vm_image "$OUTDIR/img" $IMAGE_ARGS

gate_info "[arm64] Running probes and Eden-only unit tests on EdenOS"
/usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUTDIR" "$GATE_OUT" "$FRAMEWORKS" "$EDEN_TESTS" <<'PY' || gate_die "EdenOS probes failed; see $OUTDIR"
import re
import sys
import time
from pathlib import Path

lib, out_dir, gate_out, fws = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4].split()
eden_tests = sys.argv[5].split()
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

def is_red(img):
    r, g, b = img.pixel(560, 380)
    return r > 200 and g < 80 and b < 80

with EdenVM(f"{out_dir}/img", out_dir) as vm:
    # Keep one real focused application window alive while the probes run so
    # GetFrontProcess has a live front process to report.
    hide_probe = "/usr/local/bin/behistun183-eden-hidshow_test"
    child_pid = vm.start(f"{hide_probe} child", "/tmp/behistun183-child.log")
    ready = vm.wait_until(
        lambda: vm.run("test -s /tmp/behistun183-child.info")[0] == 0, 10)
    info = vm.read("/tmp/behistun183-child.info")
    m = re.search(r"pid=(\d+)\s+wid=(\d+)", info)
    vm.check("hidshow_child_ready", bool(ready and m), info)
    visible_before = False
    if m:
        visible_before = vm.wait_screen("hidshow-visible-before.png", is_red, 8)

    for fw in fws:
        rc, text = vm.run(f"/usr/local/bin/behistun183-{fw}", 40)
        Path(gate_out, f"eden-{fw}.out").write_text(text + "\n")
        ok = (rc == 0 and "FAILS=0" in text and "BEHISTUN-ISSUE183-" in text)
        vm.check(f"{fw}_probe", ok, f"rc={rc} lines={len(text.splitlines())}")
    for name in eden_tests:
        rc, text = vm.run(f"/usr/local/bin/behistun183-eden-{name}", 60)
        Path(gate_out, f"eden-only-{name}.out").write_text(text + "\n")
        ok = (rc == 0 and "FAILS=0" in text and "BEHISTUN-ISSUE183-EDEN-" in text)
        vm.check(f"eden_{name}", ok, f"rc={rc} tail={text[-240:]!r}")

    # Cross-process ShowHideProcess proof: compositor window disappears and
    # comes back, backed by the same server state that IsProcessVisible reads.
    if m:
        pid, wid = int(m.group(1)), int(m.group(2))
        if not visible_before:
            visible_before = vm.wait_screen("hidshow-visible-before.png", is_red, 8)
        vm.check("hidshow_window_visible_before", visible_before)
        rc, text = vm.run(f"{hide_probe} hide {pid} {wid}", 20)
        vm.check("hidshow_hide_probe",
                 rc == 0 and "FAILS=0" in text and
                 "BEHISTUN-ISSUE183-EDEN-HIDESHOW-DONE" in text,
                 f"rc={rc} out={text!r}")
        hidden = vm.wait_screen("hidshow-window-hidden.png",
                                lambda img: not is_red(img), 8)
        vm.check("hidshow_window_disappeared", hidden)
        rc, text = vm.run(f"{hide_probe} show {pid} {wid}", 20)
        vm.check("hidshow_show_probe",
                 rc == 0 and "FAILS=0" in text and
                 "BEHISTUN-ISSUE183-EDEN-HIDESHOW-DONE" in text,
                 f"rc={rc} out={text!r}")
        restored = vm.wait_screen("hidshow-window-restored.png", is_red, 8)
        vm.check("hidshow_window_restored", restored)
        vm.run(f"kill -9 {pid} 2>/dev/null", 5)
    else:
        vm.run(f"kill -9 {child_pid} 2>/dev/null", 5)

    # Hidden apps cannot show ordinary windows, while shield-level windows are
    # never hidden and can still be shown by a hidden app.
    rc, text = vm.run(f"{hide_probe} shield", 30)
    Path(gate_out, "eden-only-shield.out").write_text(text + "\n")
    vm.check("hidshow_shield_rules",
             rc == 0 and "FAILS=0" in text and
             "BEHISTUN-ISSUE183-EDEN-HIDESHOW-DONE" in text,
             f"rc={rc} tail={text[-400:]!r}")

    # Security: the lock screen's loginwindow cannot be hidden from another
    # process and the lock remains on screen.
    rc, text = vm.run(f"{hide_probe} lw LOCK", 20)
    Path(gate_out, "lock-request.out").write_text(text + "\n")
    vm.check("lock_request", rc == 0 and "OK locked" in text, f"rc={rc} out={text!r}")
    locked = False
    lw_pid = None
    status = ""
    for _ in range(60):
        rc, status = vm.run(f"{hide_probe} lw STATUS", 15)
        if "state=LOCKED" in status:
            pm = re.search(r"pid=(\d+)", status)
            lw_pid = int(pm.group(1)) if pm else None
            locked = lw_pid is not None
            break
        time.sleep(0.1)
    vm.check("lock_screen_active", locked, status)
    if locked and lw_pid is not None:
        time.sleep(0.7)
        before = vm.screenshot("lock-before-attack.png")
        rc, text = vm.run(f"{hide_probe} hidepid {lw_pid}", 20)
        Path(gate_out, "lock-hide-attack.out").write_text(text + "\n")
        m2 = re.search(r"PSN_RC=(\d+) HIDE_RC=(-?\d+) HIDDEN_RC=(-?\d+) HIDDEN=(\d+)", text)
        denied = False
        if rc == 0 and m2:
            psn_rc, hide_rc, hidden_rc, hidden_val = map(int, m2.groups())
            denied = (psn_rc == 0 and hide_rc != 0 and
                      hidden_rc == 0 and hidden_val == 0)
        vm.check("loginwindow_hide_denied", denied,
                 f"rc={rc} out={text.replace(chr(10), ' | ')!r}")
        time.sleep(0.5)
        after = vm.screenshot("lock-after-attack.png")
        diff = before.diff_ratio(after, step=2)
        vm.check("lock_screen_stays_visible", diff["diff_ratio"] < 0.02,
                 f"diff_ratio={diff['diff_ratio']} diff_pixels={diff['diff_pixels']} "
                 f"total_pixels={diff['total_pixels']}")
        rc, status2 = vm.run(f"{hide_probe} lw STATUS", 15)
        vm.check("lock_still_locked",
                 rc == 0 and "state=LOCKED" in status2 and "locked=1" in status2,
                 status2)
sys.exit(vm.finish())
PY

gate_info "[arm64] Comparing every CHECK line against host macOS"
for _fw in $FRAMEWORKS; do
    sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare \
        "$GATE_OUT/host-$_fw.out" "$GATE_OUT/eden-$_fw.out" "$_fw"
done

gate_info "BEHISTUN-ISSUE-183-SYMBOLS-PASS"
