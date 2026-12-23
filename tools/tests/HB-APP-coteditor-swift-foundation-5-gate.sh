#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-coteditor-swift-foundation-5-gate.sh
# Host-first + live arm64 HVF differential parity gate for APP-COTEDITOR-SWIFT-FOUNDATION-5
# (CotEditor 7.2.1 Swift Foundation FormatStyle: 43 symbols).
#
# Usage:
#   sh tools/tests/HB-APP-coteditor-swift-foundation-5-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-probe}"
    OUT="/tmp/hb-app-coteditor-swift-foundation-5.out"
    ERR="/tmp/hb-app-coteditor-swift-foundation-5.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-FAIL reason=missing_probe path=$PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-COTEDITOR-SWIFT-FOUNDATION-5|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-COTEDITOR-SWIFT-FOUNDATION-5"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-COTEDITOR-SWIFT-FOUNDATION-5" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/swift/app_coteditor_formatstyle_test.swift"
HOST_BIN="$GATE_OUT/host-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_ARCH=$(uname -m)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
mkdir -p "$GATE_OUT"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS Swift Foundation FormatStyle oracle (${HOST_ARCH}-apple-macos15.0)"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macos15.0" -sdk "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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

check_foundation_exports() {
    _arch="$1"
    _fw="$2"
    _overlay="$3"

    if ! otool -l "$_overlay" | awk '/cmd LC_REEXPORT_DYLIB/{f=1} f && /name \/System\/Library\/Frameworks\/Foundation\.framework\/Versions\/C\/Foundation/{found=1; exit} END{exit !found}'; then
        gate_die "[$_arch] libswiftFoundation.dylib missing LC_REEXPORT_DYLIB to Foundation.framework"
    fi

    /usr/bin/python3 - "$_fw" <<'PY'
import subprocess, sys

fw = sys.argv[1]
target_43 = [
    "_$s10Foundation11FormatStylePA2A09ByteCountbC0VRszrlE04byteE05style12allowedUnits13spellsOutZero014includesActualdE0A2E0C0O_AE0I0VS2btFZ",
    "_$s10Foundation20ByteCountFormatStyleV0E0O4fileyA2EmFWC",
    "_$s10Foundation20ByteCountFormatStyleV0E0O6binaryyA2EmFWC",
    "_$s10Foundation20ByteCountFormatStyleV0E0OMa",
    "_$s10Foundation20ByteCountFormatStyleV10AttributedVAA0dE0AAMc",
    "_$s10Foundation20ByteCountFormatStyleV10AttributedVMa",
    "_$s10Foundation20ByteCountFormatStyleV10attributedAC10AttributedVvg",
    "_$s10Foundation20ByteCountFormatStyleV5UnitsV3allAEvgZ",
    "_$s10Foundation20ByteCountFormatStyleV5UnitsV5bytesAEvgZ",
    "_$s10Foundation20ByteCountFormatStyleV5UnitsVMa",
    "_$s10Foundation20ByteCountFormatStyleVAA0dE0AAMc",
    "_$s10Foundation20ByteCountFormatStyleVMa",
    "_$s10Foundation11FormatStylePAAE4list4type5widthAA04ListbC0VyAA06StringC0Vqd__GAH0G4TypeOyAJqd___G_AH5WidthOyAJqd___GtAKRszSTRd__SS7ElementRtd__lFZ",
    "_$s10Foundation11StringStyleVMn",
    "_$s10Foundation15ListFormatStyleV0B4TypeO3andyAEyxq__GAGmAA0cD0RzSTR_7ElementQy_0C5InputRtzSS0C6OutputRtzr0_lFWC",
    "_$s10Foundation15ListFormatStyleV0B4TypeOMn",
    "_$s10Foundation15ListFormatStyleV5WidthO5shortyAEyxq__GAGmAA0cD0RzSTR_7ElementQy_0C5InputRtzSS0C6OutputRtzr0_lFWC",
    "_$s10Foundation15ListFormatStyleV5WidthO6narrowyAEyxq__GAGmAA0cD0RzSTR_7ElementQy_0C5InputRtzSS0C6OutputRtzr0_lFWC",
    "_$s10Foundation15ListFormatStyleV5WidthO8standardyAEyxq__GAGmAA0cD0RzSTR_7ElementQy_0C5InputRtzSS0C6OutputRtzr0_lFWC",
    "_$s10Foundation15ListFormatStyleV5WidthOMn",
    "_$s10Foundation15ListFormatStyleVMn",
    "_$s10Foundation15ListFormatStyleVyxq_GAA0cD0AAMc",
    "_$sST10FoundationE9formattedy12FormatOutputQyd__qd__0C5InputQyd__RszAA0C5StyleRd__lF",
    "_$s10Foundation11FormatStylePA2A3URLVABVRszrlE3urlAFvgZ",
    "_$s10Foundation3URLV11FormatStyleV22ComponentDisplayOptionV5neverAGvgZ",
    "_$s10Foundation3URLV11FormatStyleV22ComponentDisplayOptionVMa",
    "_$s10Foundation3URLV11FormatStyleV6schemeyA2E22ComponentDisplayOptionVF",
    "_$s10Foundation3URLV11FormatStyleVAadAMc",
    "_$s10Foundation3URLV11FormatStyleVMa",
    "_$s10Foundation3URLV9formattedy12FormatOutputQzxAA0D5StyleRzAC0D5InputRtzlF",
    "_$s10Foundation11FormatStylePA2A4DateVABVRszrlE8dateTimeAFvgZ",
    "_$s10Foundation4DateV11FormatStyleV04TimeD0V7omittedAGvgZ",
    "_$s10Foundation4DateV11FormatStyleV04TimeD0V9shortenedAGvgZ",
    "_$s10Foundation4DateV11FormatStyleV04TimeD0VMa",
    "_$s10Foundation4DateV11FormatStyleV0bD0V11abbreviatedAGvgZ",
    "_$s10Foundation4DateV11FormatStyleV0bD0V4longAGvgZ",
    "_$s10Foundation4DateV11FormatStyleV0bD0VMa",
    "_$s10Foundation4DateV11FormatStyleVAadAMc",
    "_$s10Foundation4DateV11FormatStyleVMa",
    "_$s10Foundation4DateV9formatted4date4timeSSAC11FormatStyleV0bG0V_AH04TimeG0VtF",
    "_$sSz10FoundationE9formattedSSyF",
    "_$sSz10FoundationE9formattedy12FormatOutputQyd__qd__0C5InputQyd__RszAA0C5StyleRd__lF",
    "_$sSz10FoundationE9formattedy12FormatOutputQyd__qd__AA0C5StyleRd__Sz0C5InputRpd__lF",
]

out = subprocess.check_output(["nm", "-gU", fw], text=True)
defined = set()
for line in out.splitlines():
    parts = line.split()
    if len(parts) >= 3 and parts[1] in ("T", "D", "S", "B", "R", "I"):
        defined.add(parts[2])

missing = [s for s in target_43 if s not in defined]
if missing:
    print(f"OVERLAY-EXPORT-FAIL missing={len(missing)}/43: {missing[:10]}", file=sys.stderr)
    sys.exit(1)
print("OVERLAY-EXPORT-PASS 43/43 target Swift Foundation FormatStyle symbols exported")
PY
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
        gate_die "HB-APP-coteditor-swift-foundation-5-gate.sh supports arm64 HVF only (got $_arch)"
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
    "sh /usr/local/bin/HB-APP-coteditor-swift-foundation-5-gate.sh --guest",
    "echo APP_COTEDITOR_SWIFT_FOUNDATION_5_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_COTEDITOR_SWIFT_FOUNDATION_5_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-PROBE-DONE")):
        probe_lines.append(line)
        if line == "HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-PASS" not in clean or "APP_COTEDITOR_SWIFT_FOUNDATION_5_END_RC=0" not in clean:
    print(f"HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "HB-APP-coteditor-swift-foundation-5-gate.sh supports arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_obj="$_outdir/HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-probe.o"
    _probe_bin="$_outdir/HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-probe"
    _fdn_overlay="$EDEN_SYSROOT/usr/lib/swift/libswiftFoundation.dylib"
    _fdn_fw="$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"

    gate_info "[$_arch] Verifying libswiftFoundation.dylib hygiene and 43 FormatStyle exports"
    gate_verify_bin "$_arch" "$_fdn_overlay"
    gate_verify_bin "$_arch" "$_fdn_fw"
    if otool -L "$_fdn_overlay" | grep -q '@rpath/'; then
        otool -L "$_fdn_overlay" >&2
        gate_die "[$_arch] libswiftFoundation.dylib has forbidden @rpath linkage"
    fi
    check_foundation_exports "$_arch" "$_fdn_fw" "$_fdn_overlay"

    gate_info "[$_arch] Cross-compiling Swift Foundation FormatStyle parity probe against EdenOS sysroot"
    xcrun swiftc -O -parse-as-library -target arm64-apple-macos15.0 -sdk "$HOST_SDK" \
        -c "$PROBE_SRC" -o "$_probe_obj"

    xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        "$_probe_obj" \
        "$_fdn_overlay" \
        "$_fdn_fw" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCore.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCoreFoundation.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftDarwin.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftDispatch.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftObjectiveC.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswift_Concurrency.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswift_StringProcessing.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswift_errno.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftos.dylib" \
        "$EDEN_SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftDarwin \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftDispatch \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftIOKit \
        -Wl,-U,__swift_FORCE_LOAD_\$_swift_Builtin_float \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftXPC \
        -lobjc -lSystem -o "$_probe_bin"

    for _dep in \
        libswiftCore.dylib \
        libswiftCoreFoundation.dylib \
        libswiftDarwin.dylib \
        libswiftDispatch.dylib \
        libswiftObjectiveC.dylib \
        libswiftFoundation.dylib \
        libswift_Concurrency.dylib \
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
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-probe"
    cp -f "$SCRIPT_DIR/HB-APP-coteditor-swift-foundation-5-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-swift-foundation-5-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-COTEDITOR-SWIFT-FOUNDATION-5-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-swift-foundation-5-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running Swift Foundation FormatStyle parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-COTEDITOR-SWIFT-FOUNDATION-5-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
