#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-P1-HW-415-backlight-gate.sh -- Verification gate for issue #415:
# Intel PWM and vendor-independent ACPI backlight control through IOGraphics.
#
# Host phase:
#   - ASan/UBSan unit test for PWM level maths, per-family Intel PWM, VBT,
#     readable minimum, 16-step key maths, _BCL/_BCM/_BQC/_BCQ mapping,
#     Windows 8+ proof, event dedupe and method selection.
#   - Static checks on display-class matching, read-only probe, guarded duty /
#     LBPC writes, source attribution, and JSON/laptop-log visibility.
#   - Compile the guest IOKit probe for arm64 and amd64.
#
# QEMU phase (arm64):
#   - QEMU has no matched backlight hardware, so EdenBacklight must stay
#     unattached.
#   - The IOKit probe must find framebuffer(s) with no brightness parameter.
#   - System Settings must pass its headless smoke test with the Displays
#     brightness slider absent (supported=0 slider=0).
#   - A brightness-key event injected through hidd must still reach an app
#     monitor when no display reports brightness support.
#
# Usage:
#   sh tools/tests/HB-P1-HW-415-backlight-gate.sh [--arch arm64|amd64|both] [--host-only]

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "P1-HW-415-backlight" "$@"

case " $GATE_ARCHES " in
    *" arm64 "*|*" amd64 "*) ;;
    *) gate_die "--arch must be arm64, amd64 or both" ;;
esac

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/kernel/eden_intel_backlight_test.c"
PROBE_SRC="$GATE_ROOT/tools/tests/eden_intel_backlight_probe.c"
DRIVER_DIR="$GATE_ROOT/Kernel/Extensions/EdenBacklight"
DRIVER_SRC="$DRIVER_DIR/EdenBacklight.cpp"
DRIVER_INTEL="$DRIVER_DIR/EdenIntelBackend.cpp"
DRIVER_ACPI="$DRIVER_DIR/EdenAcpiBackend.cpp"
DRIVER_LOGIC="$DRIVER_DIR/EdenBacklightLogic.h"
DRIVER_PLIST="$DRIVER_DIR/Info.plist"
LAPTOP_LOG_SRC="$GATE_ROOT/tools/laptop-log/eden-laptop-log.c"

for _f in "$UNIT_SRC" "$PROBE_SRC" "$DRIVER_SRC" "$DRIVER_INTEL" \
    "$DRIVER_ACPI" "$DRIVER_LOGIC" "$DRIVER_PLIST" "$LAPTOP_LOG_SRC"; do
    [ -f "$_f" ] || gate_die "Missing source: $_f"
done

mkdir -p "$GATE_OUT"
gate_info "[host] ASan/UBSan backlight logic unit test"
HOST_TEST="$GATE_OUT/eden_intel_backlight_test_host"
xcrun clang -std=c11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined \
    "$UNIT_SRC" -o "$HOST_TEST"
"$HOST_TEST" > "$GATE_OUT/host-test.log" 2>&1 || {
    cat "$GATE_OUT/host-test.log" >&2
    gate_die "host backlight logic test failed"
}
cat "$GATE_OUT/host-test.log"
grep -q '^SUMMARY checks=.* fails=0$' "$GATE_OUT/host-test.log" || \
    gate_die "host test did not report fails=0"

gate_info "[host] Static contract checks"
grep -q '<string>0x80860000&amp;0xffff0000</string>' "$DRIVER_PLIST" || \
    gate_die "Info.plist must match Intel display vendor 8086"
grep -q '<string>0x03000000&amp;0xff000000</string>' "$DRIVER_PLIST" || \
    gate_die "Info.plist must match display class 0x03"
[ "$(grep -c '<string>0x03000000&amp;0xff000000</string>' "$DRIVER_PLIST")" -ge 2 ] || \
    gate_die "Info.plist needs Intel and generic display-class personalities"
[ "$(grep -c '<string>EdenBacklight</string>' "$DRIVER_PLIST")" -ge 2 ] || \
    gate_die "Info.plist personalities must use IOClass EdenBacklight"
if grep -nE 'configWrite(16|32)|configWrite8\(' "$DRIVER_SRC" "$DRIVER_INTEL" \
    "$DRIVER_ACPI" | grep -v 'configWrite8(EB_PCI_CONFIG_LBPC' >/dev/null 2>&1; then
    gate_die "driver must only write the LBPC PCI config byte when needed"
fi
if grep -nE 'setPowerState|setMode|IOFramebuffer::set' "$DRIVER_SRC" "$DRIVER_INTEL" \
    "$DRIVER_ACPI" >/dev/null 2>&1; then
    gate_die "driver must not change power state or display modes"
fi
grep -q 'kIOPCIConfigBaseAddress0' "$DRIVER_INTEL" || \
    gate_die "Intel back end must map BAR0 read-only via kIOPCIConfigBaseAddress0"
grep -q '0x000C8258U' "$DRIVER_LOGIC" || \
    gate_die "driver must use BXT/CNP PWM duty register 0xC8258"
grep -q 'method=pwm reason=%s' "$DRIVER_SRC" || \
    gate_die "driver must log chosen method and reason"
grep -q 'method=acpi reason=%s' "$DRIVER_SRC" || \
    gate_die "driver must log chosen ACPI method and reason"
grep -q 'range=%u..%u' "$DRIVER_SRC" || \
    gate_die "driver must log level range"
grep -q 'backlight-level-range' "$DRIVER_SRC" || \
    gate_die "driver must publish backlight-level-range property"
grep -q 'intel_backlight.c' "$DRIVER_INTEL" || \
    gate_die "Intel back end must name the i915 reference source"
grep -q 'intel_pch.c' "$DRIVER_INTEL" || \
    gate_die "Intel back end must name the PCH reference source"
grep -q 'pciids.h' "$DRIVER_DIR/EdenIntelIds.h" || \
    gate_die "Intel IDs must come from upstream pciids.h"
grep -q 'acpivout.c' "$DRIVER_ACPI" || \
    gate_die "ACPI back end must name the OpenBSD reference source"
grep -q 'acpi_video.c' "$DRIVER_ACPI" || \
    gate_die "ACPI back end must name the FreeBSD reference source"
grep -q 'uacpi_latest_queried_vendor_interface' "$DRIVER_ACPI" || \
    gate_die "ACPI back end must query the uACPI Windows vendor interface"
grep -q 'UACPI_VENDOR_INTERFACE_WINDOWS_8' "$DRIVER_ACPI" || \
    gate_die "ACPI back end must detect Windows 8+ firmware"
grep -q 'EB_PCI_CONFIG_LBPC' "$DRIVER_INTEL" || \
    gate_die "Intel back end must limit config writes to LBPC"
grep -q 'backlight-method' "$LAPTOP_LOG_SRC" || \
    gate_die "eden-laptop-log must dump backlight properties"
grep -q '"Backlight"' "$LAPTOP_LOG_SRC" || \
    gate_die "eden-laptop-log must include Backlight services"
grep -q 'IODisplayBrightnessSupported()' \
    "$GATE_ROOT/Kernel/Extensions/IOHIDFamily/IOHIDSystem/IOHIDSystem.cpp" || \
    gate_die "brightness-key interception must be gated on display support"

compile_probe() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    if [ "$_arch" = "arm64" ]; then
        _extra=""
    else
        _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    # The amd64 SDK is missing a few CoreFoundation headers that live in the
    # staged sysroot; add a per-arch include shim for those files.
    _shim="$_out/include-shim"
    rm -rf "$_shim"
    mkdir -p "$_shim/CoreFoundation"
    _cf_sdk="$EDEN_SDK/System/Library/Frameworks/CoreFoundation.framework/Headers"
    _cf_sys="$EDEN_SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Headers"
    for _h in "$_cf_sys"/*.h; do
        _b=$(basename "$_h")
        [ -e "$_cf_sdk/$_b" ] || ln -sf "$_h" "$_shim/CoreFoundation/$_b"
    done
    _cf_private="$EDEN_SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/PrivateHeaders"
    if [ -d "$_cf_private" ]; then
        for _h in "$_cf_private"/*.h; do
            _b=$(basename "$_h")
            [ -e "$_shim/CoreFoundation/$_b" ] || [ -e "$_cf_sdk/$_b" ] || \
                ln -sf "$_h" "$_shim/CoreFoundation/$_b"
        done
    fi
    "$GATE_TC/usr/bin/clang" -target "$EDEN_TRIPLE" $_extra -O2 -Wall -Wextra \
        -mmacosx-version-min=10.15 --sysroot="$EDEN_SDK" --ld-path="$GATE_TC/usr/bin/ld64" \
        -isystem "$EDEN_SYSROOT/usr/include" -isystem "$EDEN_SDK/usr/include" -I"$_shim" \
        -iframework "$EDEN_SDK/System/Library/Frameworks" \
        -iframework "$EDEN_SYSROOT/System/Library/Frameworks" \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" \
        "$PROBE_SRC" -framework IOKit -framework CoreFoundation -lSystem \
        -o "$_out/eden_backlight_probe"
    chmod 755 "$_out/eden_backlight_probe"
    echo "OK [$_arch] compiled guest IOKit backlight probe"
}

for _a in $GATE_ARCHES; do
    compile_probe "$_a"
done

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    gate_info "HB-P1-HW-415-backlight host-only PASS"
    exit 0
fi

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) gate_info "HB-P1-HW-415-backlight compile-only PASS"; exit 0 ;;
esac

IMG="$GATE_OUT/img"
rm -rf "$IMG"
gate_vm_image "$IMG" "$GATE_OUT/arm64/eden_backlight_probe:/usr/local/bin/eden_backlight_probe"

gate_info "[arm64] QEMU boot: driver idle, slider hidden"
/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$IMG" "$GATE_OUT/run" <<'PYEOF'
import sys
sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

img_dir = sys.argv[2]
with EdenVM(img_dir, sys.argv[3]) as vm:
    rc, probe = vm.run("/usr/local/bin/eden_backlight_probe", 60)
    print(probe, flush=True)
    vm.check("probe_exit", rc == 0 and "EDEN_BACKLIGHT_PROBE=PASS" in probe, f"rc={rc}")
    vm.check("brightness_key_reaches_app", "EDEN_BRIGHTNESS_KEY_APP=PASS" in probe,
             "brightness keys must still reach an app when no display supports brightness")
    vm.check("driver_not_attached",
             "framebuffers=1" in probe and "brightness_supported=0" in probe
             and "attached=0" in probe,
             "QEMU has no usable backlight; driver must not attach")
    rc2, smoke = vm.run(
        "'/System/Applications/System Settings.app/Contents/MacOS/System Settings' "
        "--smoke-test-headless", 90)
    for line in smoke.splitlines():
        if "BRIGHTNESS_VISIBILITY" in line or "SS_GUI_SMOKE_RESULT" in line:
            print(line, flush=True)
    vm.check("system_settings_smoke", rc2 == 0 and "SS_GUI_SMOKE_RESULT=PASS FAILS=0" in smoke,
             f"rc={rc2}")
    vm.check("brightness_slider_hidden",
             "SS_GUI_SMOKE_BRIGHTNESS_VISIBILITY=PASS supported=0 slider=0" in smoke,
             "Displays slider must be absent when no display reports brightness")
sys.exit(vm.finish())
PYEOF

gate_info "HB-P1-HW-415-backlight PASS"
