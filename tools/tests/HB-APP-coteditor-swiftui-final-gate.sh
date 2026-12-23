#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-coteditor-swiftui-final-gate.sh
# Host-first + live arm64 HVF differential parity gate for APP-COTEDITOR-SWIFTUI-FINAL
# (All 31 remaining CotEditor 7.2.1 SwiftUI ABI symbols -> SwiftUI 0 missing).
#
# Usage:
#   sh tools/tests/HB-APP-coteditor-swiftui-final-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-COTEDITOR-SWIFTUI-FINAL-probe}"
    OUT="/tmp/hb-app-coteditor-swiftui-final.out"
    ERR="/tmp/hb-app-coteditor-swiftui-final.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-COTEDITOR-SWIFTUI-FINAL-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    echo ""
    echo "--- PARITY BEGIN ---"
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PARITY STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-COTEDITOR-SWIFTUI-FINAL|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-COTEDITOR-SWIFTUI-FINAL-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-COTEDITOR-SWIFTUI-FINAL-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-COTEDITOR-SWIFTUI-FINAL-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-COTEDITOR-SWIFTUI-FINAL-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-COTEDITOR-SWIFTUI-FINAL"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-COTEDITOR-SWIFTUI-FINAL" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/swiftui/app_coteditor_swiftui_final_test.swift"
HOST_BIN="$GATE_OUT/host-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_ARCH=$(uname -m)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
mkdir -p "$GATE_OUT"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS SwiftUI oracle (${HOST_ARCH}-apple-macos26.0)"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macos26.0" -sdk "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-COTEDITOR-SWIFTUI-FINAL-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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

    if [ "$_arch" != "arm64" ]; then
        gate_die "HB-APP-coteditor-swiftui-final-gate.sh supports arm64 HVF only (got $_arch)"
    fi

    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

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

guest_cmds = [
    "sh /usr/local/bin/HB-APP-coteditor-swiftui-final-gate.sh --guest",
    "echo APP_COTEDITOR_SWIFTUI_FINAL_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_COTEDITOR_SWIFTUI_FINAL_END_RC=(\d+)")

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

probe_lines = []
for line in clean.splitlines():
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-COTEDITOR-SWIFTUI-FINAL-PROBE-DONE")):
        probe_lines.append(line)
        if line == "HB-APP-COTEDITOR-SWIFTUI-FINAL-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-COTEDITOR-SWIFTUI-FINAL-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-COTEDITOR-SWIFTUI-FINAL-PASS" not in clean or "APP_COTEDITOR_SWIFTUI_FINAL_END_RC=0" not in clean:
    print(f"HB-APP-COTEDITOR-SWIFTUI-FINAL-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-COTEDITOR-SWIFTUI-FINAL-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_app_audit() {
    _arch="$1"
    _audit_dir="$GATE_ROOT/../build/app-corpus/audit-$_arch"
    _scoreboard="$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py"
    [ -f "$_scoreboard" ] || _scoreboard="$GATE_ROOT/tools/tests/app_scoreboard.py"
    if [ ! -f "$_scoreboard" ] || [ ! -d "$_audit_dir" ]; then
        gate_info "[$_arch] Skipping static app audit (scoreboard or audit dir unavailable)"
        return 0
    fi
    gate_info "[$_arch] Running coteditor static audit"
    /usr/bin/python3 "$_scoreboard" audit --app coteditor || true
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
with open(os.path.join(audit_dir, "coteditor.json")) as f:
    d = json.load(f)
bad_libs = [
    k for k in d.get("missing_libs", {})
    if "SwiftUI.framework" in k or "SwiftUICore.framework" in k
]
bad_syms = d.get("missing_by_library", {}).get("SwiftUI", [])
if bad_libs or bad_syms:
    print(f"AUDIT-FAIL coteditor SwiftUI: libs={bad_libs} syms={bad_syms}", file=sys.stderr)
    sys.exit(1)
print("AUDIT-PASS coteditor SwiftUI: 0 missing symbols, 0 missing libs")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "HB-APP-coteditor-swiftui-final-gate.sh supports arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_obj="$_outdir/HB-APP-COTEDITOR-SWIFTUI-FINAL-probe.o"
    _probe_bin="$_outdir/HB-APP-COTEDITOR-SWIFTUI-FINAL-probe"
    _sdk_stage="$GATE_BUILD/sdk-edenos-$_arch"
    _obj="$GATE_BUILD/obj-swiftui-$_arch"
    _oag_src="$GATE_ROOT/Frameworks/AttributeGraph/OpenAttributeGraph/Sources"
    _oc_inc="$GATE_ROOT/Frameworks/Combine/OpenCombine/Sources/COpenCombineHelpers/include"
    _suicore_inc="$GATE_ROOT/Frameworks/SwiftUICore/EdenSwiftUICore/include"
    _sui_bin="$EDEN_SYSROOT/System/Library/Frameworks/SwiftUI.framework/Versions/A/SwiftUI"
    _suic_bin="$EDEN_SYSROOT/System/Library/Frameworks/SwiftUICore.framework/Versions/A/SwiftUICore"

    gate_info "[$_arch] Verifying SwiftUI.framework hygiene and zero @rpath linkage"
    gate_verify_bin "$_arch" "$_sui_bin"
    if otool -L "$_sui_bin" | grep -q '@rpath/'; then
        otool -L "$_sui_bin" >&2
        gate_die "[$_arch] SwiftUI.framework has forbidden @rpath linkage"
    fi

    gate_info "[$_arch] Cross-compiling SwiftUI probe against EdenOS SwiftUI & sysroot"
    xcrun swiftc -O -parse-as-library \
        -swift-version 5 \
        -cxx-interoperability-mode=default \
        -target arm64-apple-macos14.0 -sdk "$HOST_SDK" \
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
        -c "$PROBE_SRC" -o "$_probe_obj"

    xcrun clang -arch arm64 -mmacosx-version-min=14.0 -isysroot "$HOST_SDK" \
        "$_probe_obj" \
        "$_sui_bin" \
        "$_suic_bin" \
        "$EDEN_SYSROOT/System/Library/PrivateFrameworks/AttributeGraph.framework/Versions/A/AttributeGraph" \
        "$EDEN_SYSROOT/System/Library/Frameworks/Combine.framework/Versions/A/Combine" \
        "$EDEN_SYSROOT/System/Library/Frameworks/CoreTransferable.framework/Versions/A/CoreTransferable" \
        "$EDEN_SYSROOT/System/Library/Frameworks/DeveloperToolsSupport.framework/Versions/A/DeveloperToolsSupport" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftObservation.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftUniformTypeIdentifiers.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCore.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCoreFoundation.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftObjectiveC.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftFoundation.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswift_Concurrency.dylib" \
        "$EDEN_SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
        "$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftDispatch \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftDarwin \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftIOKit \
        -Wl,-U,__swift_FORCE_LOAD_\$_swift_Builtin_float \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftCoreImage \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftMetal \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftOSLog \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftQuartzCore \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftUniformTypeIdentifiers \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftsimd \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftSpatial \
        -lobjc -lSystem -o "$_probe_bin"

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

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-COTEDITOR-SWIFTUI-FINAL-probe"
    cp -f "$SCRIPT_DIR/HB-APP-coteditor-swiftui-final-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-swiftui-final-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-COTEDITOR-SWIFTUI-FINAL-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-swiftui-final-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running SwiftUI final parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-COTEDITOR-SWIFTUI-FINAL-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
