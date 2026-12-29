#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-APPKIT-swiftui-fixes-gate.sh -- Host macOS + arm64 EdenOS differential
# gate for SwiftUI regression probes. Select the probe with SWIFTUI_PROBE:
#   state  -> app_swiftui_state_initial_value_test.swift (#285)
#   dialog -> app_swiftui_alert_mouse_test.swift (#287)
#   updates -> app_swiftui_onchange_environment_test.swift (#286, #290)
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"

PROBE_KIND="${SWIFTUI_PROBE:-state}"
case "$PROBE_KIND" in
    state)
        PROBE_FILE="app_swiftui_state_initial_value_test.swift"
        PROBE_SLUG="state-initial-value"
        ;;
    dialog)
        PROBE_FILE="app_swiftui_alert_mouse_test.swift"
        PROBE_SLUG="alert-mouse"
        ;;
    updates)
        PROBE_FILE="app_swiftui_onchange_environment_test.swift"
        PROBE_SLUG="onchange-environment"
        ;;
    *)
        GATE_ID="APPKIT-SWIFTUI-FIXES"
        gate_die "Unknown SWIFTUI_PROBE='$PROBE_KIND' (expected state|dialog|updates)"
        ;;
esac
GATE_OUT="${GATE_OUT:-/tmp/eden-gate-APPKIT-SWIFTUI-FIXES-$PROBE_KIND}"
gate_init "APPKIT-SWIFTUI-FIXES" "$@"
PROBE_SRC="$GATE_ROOT/tools/tests/apitests/swiftui/$PROBE_FILE"
[ -f "$PROBE_SRC" ] || gate_die "Missing SwiftUI probe source: $PROBE_SRC"

HOST_SDK=$(xcrun --show-sdk-path)
HOST_OUT="$GATE_OUT/host-$PROBE_SLUG.out"

gate_info "Building and running host macOS SwiftUI oracle"
xcrun swiftc -O -parse-as-library -swift-version 5 -sdk "$HOST_SDK" \
    -framework SwiftUI -framework AppKit -framework Foundation -framework CoreGraphics \
    "$PROBE_SRC" -o "$GATE_OUT/host-$PROBE_SLUG"
"$GATE_OUT/host-$PROBE_SLUG" > "$HOST_OUT" || {
    cat "$HOST_OUT" >&2
    gate_die "Host SwiftUI probe failed"
}
cat "$HOST_OUT"
grep -q '^FAILS=0$' "$HOST_OUT" || gate_die "Host SwiftUI probe reported failures"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

build_guest() {
    _arch="$1"
    gate_arch_vars "$_arch"
    if [ "$_arch" = "arm64" ]; then
        _target="arm64-apple-macos14.0"
        _swift_extra=""
        _clang_arch="arm64"
    else
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma"
        _clang_arch="x86_64"
    fi
    _out="$GATE_OUT/$_arch"
    mkdir -p "$_out"
    _sdk_stage="$GATE_BUILD/sdk-edenos-$_arch"
    _obj="$GATE_BUILD/obj-swiftui-$_arch"
    _oag_src="$GATE_ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"
    _oc_inc="$GATE_ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
    _suicore_inc="$GATE_ROOT/Frameworks/SwiftUICore/EdenSwiftUICore/include"
    _sr="$GATE_BUILD/sysroot-$_arch"
    _sui_bin="$_sr/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"
    _suic_bin="$_sr/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore"
    _probe_bin="$_out/$PROBE_SLUG"

    [ -d "$_sdk_stage" ] || gate_die "[$_arch] missing staged SwiftUI SDK at $_sdk_stage"
    gate_verify_bin "$_arch" "$_sui_bin"
    gate_verify_bin "$_arch" "$_suic_bin"

    xcrun swiftc -O -parse-as-library \
        -swift-version 5 \
        -cxx-interoperability-mode=default \
        -D EDENOS \
        -target "$_target" -sdk "$HOST_SDK" $_swift_extra \
        -F "$_sdk_stage/System/Library/PrivateFrameworks" \
        -I "$_sdk_stage/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/Combine.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/CoreTransferable.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/Modules" \
        -I "$_sdk_stage/usr/lib/swift" \
        -I "$_oc_inc" \
        -I "$_oag_src/Platform/include" \
        -I "$_oag_src/Utilities/include" \
        -I "$_oag_src/OpenAttributeGraphCxx/include" \
        -I "$_suicore_inc" \
        -I "$_obj/spi_inc" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        "$PROBE_SRC" \
        "$_sui_bin" "$_suic_bin" \
        "$_sr/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph" \
        "$_sr/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
        "$_sr/usr/lib/swift/libswiftObservation.dylib" \
        -framework AppKit -framework QuartzCore -framework CoreGraphics \
        -framework CoreText -framework Foundation \
        -o "$_probe_bin"

    for _dep in \
        libswiftCore.dylib \
        libswiftCoreFoundation.dylib \
        libswift_Concurrency.dylib \
        libswiftDarwin.dylib \
        libswiftDispatch.dylib \
        libswiftObjectiveC.dylib \
        libswiftFoundation.dylib \
        libswiftObservation.dylib \
        libswiftUniformTypeIdentifiers.dylib \
        libswift_StringProcessing.dylib \
        libswift_errno.dylib \
        libswiftos.dylib; do
        install_name_tool -change "@rpath/$_dep" "/usr/lib/swift/$_dep" "$_probe_bin" 2>/dev/null || true
    done
    codesign -f -s - "$_probe_bin" 2>/dev/null || true
    gate_verify_bin "$_arch" "$_probe_bin"
    chmod 755 "$_probe_bin"
}

for _a in $GATE_ARCHES; do
    gate_info "[$_a] Compiling $PROBE_KIND SwiftUI probe against EdenOS"
    build_guest "$_a"
done

case " $GATE_ARCHES " in
    *" arm64 "*) ;;
    *) gate_info "amd64 compile-only per arm64 HVF rule"; exit 0 ;;
esac

OUTDIR="$GATE_OUT/arm64"
gate_info "[arm64] Building image and running $PROBE_KIND probe"
gate_vm_image "$OUTDIR/img" "$OUTDIR/$PROBE_SLUG:/usr/local/bin/$PROBE_SLUG"
EDEN_OUT="$OUTDIR/eden.out"

/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$OUTDIR" "$PROBE_SLUG" "$EDEN_OUT" <<'PYEOF'
import sys
sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

out_dir, slug, eden_out = sys.argv[2], sys.argv[3], sys.argv[4]
lines = []
with EdenVM(f"{out_dir}/img", out_dir) as vm:
    rc, text = vm.run(f"/usr/local/bin/{slug}", 60)
    for line in text.splitlines():
        if line.startswith(("CHECK ", "CALL ", "FAILS=")) or line.endswith("-PROBE-DONE"):
            lines.append(line)
            print(line, flush=True)
    with open(eden_out, "w") as f:
        f.write("\n".join(lines) + ("\n" if lines else ""))
    vm.check("probe_exit", rc == 0 and any(l == "FAILS=0" for l in lines), f"rc={rc}")
sys.exit(vm.finish())
PYEOF

gate_diff_compare "$HOST_OUT" "$EDEN_OUT" "APPKIT-SWIFTUI-${PROBE_KIND}-arm64"
gate_info "HB-APPKIT-SWIFTUI-FIXES-PASS ($PROBE_KIND)"
