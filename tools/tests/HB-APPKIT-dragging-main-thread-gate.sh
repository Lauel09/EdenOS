#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-APPKIT-dragging-main-thread-gate.sh -- EdenOS-internal regression gate
# for #243: drag manager callbacks dispatched from its mach reader thread run
# on the main thread in default/tracking run loop modes, preserve order, and
# do not block the reader thread.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "APPKIT-DRAGGING-MAIN-THREAD" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/appkit/nsdragging_manager_main_thread_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS [host-only] EdenOS-internal drag reader thread assertions skipped on macOS"
    exit 0
fi

compile_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    _sdk="$EDEN_SDK"
    _extra=""
    if [ "$_arch" = "amd64" ]; then
        _extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        for _cand in \
            "$GATE_ROOT/out/amd64-sdk" \
            "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-amd64.sdk" \
            "$GATE_BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-x86_64.sdk"; do
            if [ -f "$_cand/usr/include/stdarg.h" ]; then
                _sdk="$_cand"
                break
            fi
        done
        [ -f "$_sdk/usr/include/stdarg.h" ] || gate_die "[amd64] missing x86_64 SDK headers"
    fi
    "$GATE_TC/usr/bin/clang" -target "$([ "$_arch" = arm64 ] && echo aarch64 || echo x86_64)-apple-darwin" \
        $_extra -O2 -Wall -Wno-deprecated-declarations \
        -Wno-missing-method-return-type -Wno-ignored-pragmas -Wno-nullability-completeness \
        -mmacosx-version-min=10.15 --sysroot="$_sdk" --ld-path="$GATE_TC/usr/bin/ld64" \
        -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
        -isystem "$EDEN_SYSROOT/usr/include" \
        -isystem "$_sdk/usr/include" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/PrivateFrameworks" \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" -L"$EDEN_SYSROOT/usr/lib/swift" \
        "$PROBE_SRC" \
        -framework AppKit -framework CoreGraphics -framework Foundation \
        -framework CoreFoundation -framework SkyLight -lobjc -lpthread \
        -o "$_out/nsdragging_manager_main_thread_test"
    chmod 755 "$_out/nsdragging_manager_main_thread_test"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" >/dev/null
    echo "OK [$_arch] compiled drag main-thread probe; AppKit hygiene PASS"
}

for _a in $GATE_ARCHES; do
    compile_arch "$_a"
done

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) echo "OK [amd64] compile-only per arm64 HVF rule"; exit 0 ;;
esac

OUTDIR="$GATE_OUT/arm64"
gate_info "[arm64] Building desktop image and running drag main-thread probe"
gate_vm_image "$OUTDIR/img" "$OUTDIR/nsdragging_manager_main_thread_test:/usr/local/bin/nsdragging-manager-main-thread"

/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$OUTDIR" <<'PYEOF'
import sys
sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

out_dir = sys.argv[2]
with EdenVM(f"{out_dir}/img", out_dir) as vm:
    rc, text = vm.run("/usr/local/bin/nsdragging-manager-main-thread", 60)
    for line in text.splitlines():
        if line.startswith(("CHECK ", "APPKIT-DRAGGING-MAIN-THREAD")):
            print(line, flush=True)
    vm.check("probe_exit", rc == 0 and "FAILS=0" in text,
             f"rc={rc}")
    vm.check("all_checks_on_main_thread_in_order",
             "CHECK destination_order_main_default: 1" in text
             and "CHECK destination_order_main_tracking: 1" in text
             and "CHECK destination_nonblocking_default: 1" in text
             and "CHECK destination_nonblocking_tracking: 1" in text
             and "CHECK source_order_main: 1" in text
             and "CHECK source_nonblocking: 1" in text,
             "default/tracking destination and source callbacks")
sys.exit(vm.finish())
PYEOF
gate_info "HB-APPKIT-DRAGGING-MAIN-THREAD-PASS"
