#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-iterm2-charts-gate.sh
# Differential parity & ABI gate for APP-ITERM2-CHARTS-1:
#   - Compiles app_iterm2_charts_test.swift against host macOS Charts first
#   - Verifies nm -gU exports all 59 iterm2 _$s6Charts* / SwiftUI / Plottable ABI symbols on arm64 & amd64
#   - Cross-compiles against EdenOS Charts + SwiftUI and runs arm64 HVF diff-oracle (FAILS=0, mismatches=0)
#   - Verifies app_scoreboard.py audit --app iterm2 has 0 Charts missing libraries and 0 Charts missing symbols
#
# Usage:
#   sh tools/tests/HB-APP-iterm2-charts-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-ITERM2-CHARTS-probe}"
    OUT="/tmp/hb-app-iterm2-charts.out"
    ERR="/tmp/hb-app-iterm2-charts.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-ITERM2-CHARTS-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
        exit 1
    fi

    RC=0
    DYLD_SHARED_REGION=avoid "$PARITY_PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PARITY STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-ITERM2-CHARTS|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-ITERM2-CHARTS-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-ITERM2-CHARTS-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-ITERM2-CHARTS-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-ITERM2-CHARTS-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-iterm2-charts"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-ITERM2-CHARTS" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/charts/app_iterm2_charts_test.swift"
HOST_BIN="$GATE_OUT/host-app-iterm2-charts-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
OAG_SRC="$GATE_ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"
OC_INC="$GATE_ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
SUICORE_INC="$GATE_ROOT/Frameworks/SwiftUICore/EdenSwiftUICore/include"

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle (compile against real Apple Charts first)
gate_info "Compiling & running host macOS Charts differential oracle"
xcrun swiftc -O -parse-as-library -swift-version 5 -sdk "$HOST_SDK" \
    -framework Charts -framework SwiftUI -framework CoreGraphics -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-ITERM2-CHARTS-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
gate_info "Host macOS Charts oracle PASS ($(grep '^CHECKS=' "$HOST_OUT"))"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

check_abi_exports() {
    _arch="$1"
    _sysroot="$GATE_BUILD/sysroot-$_arch"
    _fw_bin="$_sysroot/System/Library/Frameworks/Charts.framework/Versions/A/Charts"

    [ -f "$_fw_bin" ] || gate_die "[$_arch] Missing $_fw_bin"
    gate_verify_bin "$_arch" "$_fw_bin"

    _missing=0
    _found=0
    for _sym in \
        '_$s6Charts10ChartProxyV8position4forX12CoreGraphics7CGFloatVSgx_tAA9PlottableRzlF' \
        '_$s6Charts10ChartProxyVMa' \
        '_$s6Charts10ChartProxyVMn' \
        '_$s6Charts11BuilderPairVMn' \
        '_$s6Charts11BuilderPairVyxq_GAA12ChartContentA2aERzAaER_rlMc' \
        '_$s6Charts11BuilderPairVyxq_GAA8AxisMarkA2aERzAaER_rlMc' \
        '_$s6Charts12AxisGridLineV8centered6strokeACSbSg_7SwiftUI11StrokeStyleVSgtcfC' \
        '_$s6Charts12AxisGridLineVAA0B4MarkAAWP' \
        '_$s6Charts12AxisGridLineVMa' \
        '_$s6Charts12AxisGridLineVMn' \
        '_$s6Charts12ChartContentPAAE013conformanceTobC0SVvgZ' \
        '_$s6Charts12ChartContentPAAE15foregroundStyleyQrqd__7SwiftUI05ShapeE0Rd__lF' \
        '_$s6Charts12ChartContentPAAE15foregroundStyleyQrqd__7SwiftUI05ShapeE0Rd__lFQOMQ' \
        '_$s6Charts12ChartContentPAAE9lineStyleyQr7SwiftUI06StrokeE0VF' \
        '_$s6Charts12ChartContentPAAE9lineStyleyQr7SwiftUI06StrokeE0VFQOMQ' \
        '_$s6Charts13RectangleMarkV6xStart4xEnd01yD001yE0AcA14PlottableValueVyxG_AjIyq_GAKtcAA0F0RzAaLR_r0_lufC' \
        '_$s6Charts13RectangleMarkVAA12ChartContentAAWP' \
        '_$s6Charts13RectangleMarkVMa' \
        '_$s6Charts13RectangleMarkVMn' \
        '_$s6Charts14AxisMarkPresetV9automaticACvgZ' \
        '_$s6Charts14AxisMarkPresetVMa' \
        '_$s6Charts14AxisMarkValuesV9automaticACvgZ' \
        '_$s6Charts14AxisMarkValuesVMa' \
        '_$s6Charts14AxisValueLabelV8centered6anchor05multiD9Alignment19collisionResolution12offsetsMarks11orientation17horizontalSpacing08verticalO07contentACyxGSbSg_7SwiftUI9UnitPointVSgAO0H0VSgAA0bcd9CollisionJ0VAnA0bcD11OrientationV12CoreGraphics7CGFloatVSgA1_xyXEtcfC' \
        '_$s6Charts14AxisValueLabelVMn' \
        '_$s6Charts14AxisValueLabelVyxGAA0B4MarkAAMc' \
        '_$s6Charts14PlottableValueV5valueyACyxGqd___xtSyRd__lFZ' \
        '_$s6Charts14PlottableValueVMn' \
        '_$s6Charts16AxisMarkPositionV9automaticACvgZ' \
        '_$s6Charts16AxisMarkPositionVMa' \
        '_$s6Charts25AxisValueLabelOrientationV9automaticACvgZ' \
        '_$s6Charts25AxisValueLabelOrientationVMa' \
        '_$s6Charts33AxisValueLabelCollisionResolutionV9automaticACvgZ' \
        '_$s6Charts33AxisValueLabelCollisionResolutionVMa' \
        '_$s6Charts5ChartV7contentACyxGxyXE_tcfC' \
        '_$s6Charts5ChartVMn' \
        '_$s6Charts5ChartVyxG7SwiftUI4ViewAAMc' \
        '_$s6Charts8AxisMarkPAAE013conformanceTobC0SVvgZ' \
        '_$s6Charts8AxisTickV6LengthV9automaticAEvgZ' \
        '_$s6Charts8AxisTickV6LengthVMa' \
        '_$s6Charts8AxisTickV8centered6length6strokeACSbSg_AC6LengthV7SwiftUI11StrokeStyleVSgtcfC' \
        '_$s6Charts8AxisTickVAA0B4MarkAAWP' \
        '_$s6Charts8AxisTickVMa' \
        '_$s6Charts8AxisTickVMn' \
        '_$s6Charts8RuleMarkV1x6yStart4yEndAcA14PlottableValueVyxG_12CoreGraphics7CGFloatVSgAMtcAA0F0RzlufC' \
        '_$s6Charts8RuleMarkVAA12ChartContentAAWP' \
        '_$s6Charts8RuleMarkVMa' \
        '_$s6Charts8RuleMarkVMn' \
        '_$s6Charts9AxisMarksV6preset8position6values7contentACyxGAA0B10MarkPresetV_AA0bH8PositionVAA0bH6ValuesVxAA0B5ValueVctcfC' \
        '_$s6Charts9AxisMarksVMn' \
        '_$s6Charts9AxisMarksVyxGAA0B7ContentAAMc' \
        '_$s6Charts9AxisValueV2asyxSgxmAA9PlottableRzlF' \
        '_$s7SwiftUI4ViewP6ChartsE10chartXAxis7contentQrqd__yXE_tAD11AxisContentRd__lF' \
        '_$s7SwiftUI4ViewP6ChartsE10chartXAxis7contentQrqd__yXE_tAD11AxisContentRd__lFQOMQ' \
        '_$s7SwiftUI4ViewP6ChartsE12chartOverlay9alignment7contentQrAA9AlignmentV_qd__AD10ChartProxyVctAaBRd__lF' \
        '_$s7SwiftUI4ViewP6ChartsE12chartOverlay9alignment7contentQrAA9AlignmentV_qd__AD10ChartProxyVctAaBRd__lFQOMQ' \
        '_$s7SwiftUI7ForEachVyxq_q0_G6Charts12ChartContentA2eFR0_rlMc' \
        '_$sSd6Charts9PlottableAAWP' \
        '_$sSi6Charts9PlottableAAWP'
    do
        if nm -gU "$_fw_bin" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "ABI-FAIL [$_arch]: Charts missing exported symbol $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || gate_die "[$_arch] Charts ABI symbol export check failed"
    gate_info "[$_arch] nm -gU Charts ABI symbol export check PASS (${_found}/59)"
}

run_qemu_probe() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _eden_out="$_outdir/eden.out"

    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_qemu qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_qemu qemu-system-x86_64)
        _bios=$(find_edk2 edk2-x86_64-code.fd)
    fi

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

if arch == "arm64":
    cmd = [
        qemu,
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "1",
        "-bios", bios,
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-iterm2-charts-gate.sh --guest",
    "echo APP_ITERM2_CHARTS_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_ITERM2_CHARTS_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                login_pos = len(text)
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(0.8)
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

parity_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-ITERM2-CHARTS-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-ITERM2-CHARTS-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-ITERM2-CHARTS-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-ITERM2-CHARTS-PASS" not in clean or "APP_ITERM2_CHARTS_END_RC=0" not in clean:
    print(f"HB-APP-ITERM2-CHARTS-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-ITERM2-CHARTS-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_app_audit() {
    _arch="$1"
    _audit_dir="$GATE_BUILD/app-corpus/audit-$_arch"
    _scoreboard="$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py"
    if [ ! -f "$_scoreboard" ] || [ ! -d "$_audit_dir" ]; then
        gate_info "[$_arch] Skipping static app audit (scoreboard or audit dir unavailable)"
        return 0
    fi
    gate_info "[$_arch] Running iterm2 static audit"
    /usr/bin/python3 "$_scoreboard" audit --app iterm2 || true
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
with open(os.path.join(audit_dir, "iterm2.json")) as f:
    it = json.load(f)

missing_libs = it.get("missing_libs", {})
charts_libs = [k for k in missing_libs if "Charts" in k]
charts_syms = it.get("missing_by_library", {}).get("Charts", [])
if charts_libs or charts_syms:
    print(f"AUDIT-FAIL iterm2: Charts missing_libs={charts_libs} missing_syms={len(charts_syms)}", file=sys.stderr)
    sys.exit(1)

total_libs = len(missing_libs)
total_syms = sum(len(v) for v in it.get("missing_by_library", {}).values())
print(f"AUDIT-PASS iterm2 Charts_libs=0 Charts_syms=0 total_gaps={total_libs}/{total_syms}")
PY
}

# Verify ABI exports on both arm64 and amd64 without booting amd64 VM
check_abi_exports arm64
if [ -f "$GATE_BUILD/sysroot-amd64/System/Library/Frameworks/Charts.framework/Versions/A/Charts" ]; then
    check_abi_exports amd64
fi

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-ITERM2-CHARTS-probe"
    _sdk_stage="$GATE_BUILD/sdk-edenos-$_arch"
    _obj="$GATE_BUILD/obj-swiftui-$_arch"

    gate_info "[$_arch] Cross-compiling Charts parity probe against EdenOS Charts + SwiftUI"
    if [ "$_arch" = "arm64" ]; then
        _target="arm64-apple-macos14.0"
        _swift_extra=""
    else
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma"
    fi

    # shellcheck disable=SC2086
    xcrun swiftc -O -parse-as-library \
        -swift-version 5 \
        -cxx-interoperability-mode=default \
        -target "$_target" -sdk "$HOST_SDK" $_swift_extra \
        -F "$_sdk_stage/System/Library/PrivateFrameworks" \
        -I "$_sdk_stage/System/Library/Frameworks/Charts.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/SwiftUI.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/SwiftUICore.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/Modules" \
        -I "$_sdk_stage/System/Library/Frameworks/Combine.framework/Versions/A/Modules" \
        -I "$_sdk_stage/usr/lib/swift" \
        -I "$OC_INC" \
        -I "$OAG_SRC/Platform/include" \
        -I "$OAG_SRC/Utilities/include" \
        -I "$OAG_SRC/OpenAttributeGraphCxx/include" \
        -I "$SUICORE_INC" \
        -I "$_obj/spi_inc" \
        -Xcc -DOPENATTRIBUTEGRAPH=1 -Xcc -DNDEBUG=1 -Xcc -DOPENATTRIBUTEGRAPH_RELEASE=2024 -Xcc -DOPENSWIFTUI=1 -Xcc -std=c++20 \
        "$PROBE_SRC" \
        "$EDEN_SYSROOT/System/Library/Frameworks/Charts.framework/Versions/A/Charts" \
        "$EDEN_SYSROOT/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI" \
        "$EDEN_SYSROOT/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore" \
        "$EDEN_SYSROOT/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph" \
        "$EDEN_SYSROOT/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftObservation.dylib" \
        -framework AppKit -framework QuartzCore -framework CoreGraphics -framework CoreText -framework Foundation \
        -o "$_probe_bin"

    for dep in libswiftCore.dylib libswiftDarwin.dylib libswiftDispatch.dylib libswiftObjectiveC.dylib \
               libswiftCoreFoundation.dylib libswiftCoreGraphics.dylib libswiftFoundation.dylib \
               libswiftObservation.dylib libswiftQuartzCore.dylib libswiftAppKit.dylib \
               libswift_Concurrency.dylib libswift_StringProcessing.dylib libswift_errno.dylib; do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$_probe_bin" 2>/dev/null || true
    done
    codesign -f -s - "$_probe_bin" 2>/dev/null || true
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-ITERM2-CHARTS-probe"
    cp -f "$SCRIPT_DIR/HB-APP-iterm2-charts-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-iterm2-charts-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-ITERM2-CHARTS-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-iterm2-charts-gate.sh"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=180
    [ "$_arch" = "amd64" ] && _timeout=360

    gate_info "[$_arch] Building cold boot image"
    if [ "$_arch" = "arm64" ]; then
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" --boot-args "serial=3" \
            -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    else
        sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
            --root "$EDEN_SYSROOT" \
            -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
    fi
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running Charts parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-ITERM2-CHARTS-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
