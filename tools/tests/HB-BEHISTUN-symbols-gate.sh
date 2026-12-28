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
rm -rf "$OUTDIR"
mkdir -p "$OUTDIR"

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

IMAGE_ARGS=""
for _fw in $FRAMEWORKS; do
    IMAGE_ARGS="$IMAGE_ARGS $GATE_OUT/host-$_fw:/usr/local/bin/behistun183-$_fw"
done
gate_vm_image "$OUTDIR/img" $IMAGE_ARGS

gate_info "[arm64] Running probes on EdenOS"
/usr/bin/python3 - "$SCRIPT_DIR/lib" "$OUTDIR" "$GATE_OUT" "$FRAMEWORKS" <<'PY' || gate_die "EdenOS probes failed; see $OUTDIR"
import sys
from pathlib import Path

lib, out_dir, gate_out, fws = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4].split()
sys.path.insert(0, lib)
from eden_vm import EdenVM  # noqa: E402

with EdenVM(f"{out_dir}/img", out_dir) as vm:
    for fw in fws:
        rc, text = vm.run(f"/usr/local/bin/behistun183-{fw}", 40)
        Path(gate_out, f"eden-{fw}.out").write_text(text + "\n")
        ok = (rc == 0 and "FAILS=0" in text and "BEHISTUN-ISSUE183-" in text)
        vm.check(f"{fw}_probe", ok, f"rc={rc} lines={len(text.splitlines())}")
sys.exit(vm.finish())
PY

gate_info "[arm64] Comparing every CHECK line against host macOS"
for _fw in $FRAMEWORKS; do
    sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare \
        "$GATE_OUT/host-$_fw.out" "$GATE_OUT/eden-$_fw.out" "$_fw"
done

gate_info "BEHISTUN-ISSUE-183-SYMBOLS-PASS"
