#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: EdenOS Contributors
# Contributor email: contributors@edenos.org
# Year: 2026
#
# HB-APP-nsfont-inter-system-gate.sh -- EdenOS-only AppKit/CoreText system
# font contract gate for issue #173: every system UI font method resolves to
# InterVariable, Menlo/Monaco map to DejaVu Sans Mono, other monospace names
# keep JetBrains Mono, and monospacedDigitSystemFontOfSize:weight: is cached.
# Compiles the probe for both arches; runs arm64 via gate_vm_image/eden_vm.py.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "APP-NSFONT-INTER-SYSTEM" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/appkit/nsfont_inter_system_font_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS [host-only] EdenOS-only system font assertions skipped on macOS"
    exit 0
fi

compile_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    _sdk="$EDEN_SDK"
    if [ "$_arch" = "arm64" ]; then
        _target="aarch64-apple-darwin"
        _extra=""
    else
        _target="x86_64-apple-darwin"
        _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _x86_sdk="$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-x86_64.sdk"
        [ ! -f "$_x86_sdk/usr/include/stdarg.h" ] || _sdk="$_x86_sdk"
    fi
    "$GATE_TC/usr/bin/clang" -target "$_target" $_extra -O2 -Wall -Wno-deprecated-declarations \
        -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
        -mmacosx-version-min=10.15 --sysroot="$_sdk" --ld-path="$GATE_TC/usr/bin/ld64" \
        -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
        -isystem "$EDEN_SYSROOT/usr/include" \
        -isystem "$_sdk/usr/include" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/PrivateFrameworks" \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" -L"$EDEN_SYSROOT/usr/lib/swift" \
        "$PROBE_SRC" \
        -framework AppKit -framework CoreGraphics -framework CoreText -framework Foundation -framework CoreFoundation -lobjc \
        -o "$_out/nsfont_inter_system_font_test"
    chmod 755 "$_out/nsfont_inter_system_font_test"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" >/dev/null
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreText.framework/Versions/A/CoreText" >/dev/null
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D" >/dev/null
    echo "OK [$_arch] compiled system font probe; AppKit/CoreText/Onyx2D hygiene PASS"
}

for _a in $GATE_ARCHES; do
    compile_arch "$_a"
done

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) echo "OK [amd64] compile-only per arm64 HVF rule"; exit 0 ;;
esac

OUTDIR="$GATE_OUT/arm64"
gate_info "[arm64] Building desktop image and running NSFont/CTFont probe"
gate_vm_image "$OUTDIR/img" "$OUTDIR/nsfont_inter_system_font_test:/usr/local/bin/nsfont-inter-system"

/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$OUTDIR" <<'PYEOF'
import sys
sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

out_dir = sys.argv[2]
with EdenVM(f"{out_dir}/img", out_dir) as vm:
    rc, text = vm.run("/usr/local/bin/nsfont-inter-system", 60)
    for line in text.splitlines():
        if line.startswith(("CHECK ", "NSFONT_INTER_SUMMARY", "PROBE_DONE")):
            print(line, flush=True)
    vm.check("probe_exit", rc == 0 and "PROBE_DONE FAILS=0" in text and "NSFONT_INTER_SUMMARY" in text,
             f"rc={rc}")
    vm.check("all_font_methods_inter", "CHECK nsfont_system_13: PASS" in text
             and "CHECK nsfont_system_weight_bold: PASS" in text
             and "CHECK ctfont_system_ui: PASS" in text,
             "system/CTFont methods resolve InterVariable")
    vm.check("menlo_monaco_dejavu", "CHECK nsfont_menlo: PASS" in text
             and "CHECK nsfont_monaco: PASS" in text
             and "CHECK ctfont_menlo: PASS" in text
             and "CHECK ctfont_monaco: PASS" in text,
             "Menlo/Monaco map to DejaVu Sans Mono")
    vm.check("monospaced_digit_cache", "CHECK nsfont_monospaced_digit_cache: PASS" in text
             and "CHECK nsfont_monospaced_digit_cache_weight_distinct: PASS" in text,
             "monospacedDigitSystemFontOfSize:weight: cached")
sys.exit(vm.finish())
PYEOF
gate_info "HB-APP-NSFONT-INTER-SYSTEM-PASS"
