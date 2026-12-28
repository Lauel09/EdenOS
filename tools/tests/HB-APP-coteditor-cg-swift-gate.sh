#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-coteditor-cg-swift-gate.sh
# Host-first + live arm64 HVF differential parity gate for APP-COTEDITOR-CG-SWIFT-1:
#   - All 14 CoreGraphics Swift symbols bound directly from CoreGraphics.framework
#     by unmodified CotEditor 7.2.1
#   - Exercises CGPathFillRule, CGMutablePath (move/addLine/addCurve/addQuadCurve/addLines/addArc/addPath),
#     CGPath.copy(strokingWithWidth:lineCap:lineJoin:miterLimit:transform:),
#     CGContext.fillPath(using:), CGContext.showGlyphs(_:at:), and CGRect Equatable/Hashable
#   - Static scoreboard audit confirming coteditor CoreGraphics gaps == 0 (13 -> 0)
#
# Usage:
#   sh tools/tests/HB-APP-coteditor-cg-swift-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-coteditor-cg-swift-probe}"
    OUT="/tmp/hb-app-coteditor-cg-swift.out"
    ERR="/tmp/hb-app-coteditor-cg-swift.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-COTEDITOR-CG-SWIFT-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-coteditor-cg-swift|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-COTEDITOR-CG-SWIFT-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-COTEDITOR-CG-SWIFT-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    for _chk in \
        "CHECK cgpath_fill_rule:" \
        "CHECK cgmutablepath_move_addline:" \
        "CHECK cgmutablepath_addcurve:" \
        "CHECK cgmutablepath_addquadcurve:" \
        "CHECK cgmutablepath_addlines:" \
        "CHECK cgmutablepath_addarc:" \
        "CHECK cgmutablepath_addpath:" \
        "CHECK cgpath_copy_stroking:" \
        "CHECK cgcontext_fillpath_using:" \
        "CHECK cgcontext_showglyphs:" \
        "CHECK cgrect_equatable_hashable:"; do
        if ! grep -Fq "$_chk" "$OUT" || ! grep -F "$_chk" "$OUT" | grep -q "ok=1$"; then
            echo "HB-APP-COTEDITOR-CG-SWIFT-FAIL reason=missing_or_failed_check check=$_chk crashes=$CRASHES"
            exit 1
        fi
    done

    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-COTEDITOR-CG-SWIFT-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-COTEDITOR-CG-SWIFT-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-coteditor-cg-swift"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-COTEDITOR-CG-SWIFT-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/coregraphics/app_coteditor_cg_swift_test.swift"
HOST_BIN="$GATE_OUT/host-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_ARCH=$(uname -m)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
mkdir -p "$GATE_OUT"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS Swift CoreGraphics oracle (${HOST_ARCH}-apple-macos15.0)"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macos15.0" -sdk "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-COTEDITOR-CG-SWIFT-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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
    "sh /usr/local/bin/HB-APP-coteditor-cg-swift-gate.sh --guest",
    "echo APP_COT_CG_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_COT_CG_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-COTEDITOR-CG-SWIFT-PROBE-DONE")):
        if not any(l == "HB-APP-COTEDITOR-CG-SWIFT-PROBE-DONE" for l in probe_lines):
            probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in clean.splitlines():
    if any(k in line for k in ("CHECK ", "CHECKS=", "FAILS=", "HB-APP-COTEDITOR-CG-SWIFT-", "APP_COT_CG_END_RC=", "dyld:", "Symbol not found", "Library not loaded", "Segmentation fault", "Abort trap", "panic(")):
        print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-COTEDITOR-CG-SWIFT-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-COTEDITOR-CG-SWIFT-PASS" not in clean or "APP_COT_CG_END_RC=0" not in clean:
    print(f"HB-APP-COTEDITOR-CG-SWIFT-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-COTEDITOR-CG-SWIFT-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_app_audit() {
    _arch="$1"
    _audit_dir="$GATE_ROOT/../build/app-corpus/audit-$_arch"
    _scoreboard="$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py"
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
bad_libs = [k for k in d.get("missing_libs", {}) if "CoreGraphics.framework" in k]
bad_syms = d.get("missing_by_library", {}).get("CoreGraphics", [])
if bad_libs or bad_syms:
    print(f"AUDIT-FAIL coteditor CoreGraphics: libs={bad_libs} syms={bad_syms}", file=sys.stderr)
    sys.exit(1)
print("AUDIT-PASS coteditor CoreGraphics: 0 missing symbols, 0 missing libs")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_obj="$_outdir/HB-APP-coteditor-cg-swift-probe.o"
    _probe_bin="$_outdir/HB-APP-coteditor-cg-swift-probe"
    _cg_bin="$EDEN_SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics"

    gate_info "[$_arch] Verifying CoreGraphics.framework hygiene, linkage, and 14 exported Swift symbols"
    gate_verify_bin "$_arch" "$_cg_bin"
    if otool -L "$_cg_bin" | grep -qE '@rpath/|libswiftCoreGraphics\.dylib'; then
        otool -L "$_cg_bin" >&2
        gate_die "[$_arch] CoreGraphics.framework has forbidden @rpath or circular libswiftCoreGraphics linkage"
    fi
    for _sym in \
        '_$s12CoreGraphics14CGPathFillRuleO7windingyA2CmFWC' \
        '_$s12CoreGraphics14CGPathFillRuleOMa' \
        '_$sSo12CGContextRefa12CoreGraphicsE10showGlyphs_2atySays6UInt16VG_SaySo7CGPointVGtF' \
        '_$sSo12CGContextRefa12CoreGraphicsE8fillPath5usingyAC14CGPathFillRuleO_tF' \
        '_$sSo16CGMutablePathRefa12CoreGraphicsE03addB0_9transformySo06CGPathC0a_So17CGAffineTransformVtF' \
        '_$sSo16CGMutablePathRefa12CoreGraphicsE4move2to9transformySo7CGPointV_So17CGAffineTransformVtF' \
        '_$sSo16CGMutablePathRefa12CoreGraphicsE6addArc6center6radius10startAngle03endK09clockwise9transformySo7CGPointV_AC7CGFloatVA2NSbSo17CGAffineTransformVtF' \
        '_$sSo16CGMutablePathRefa12CoreGraphicsE7addLine2to9transformySo7CGPointV_So17CGAffineTransformVtF' \
        '_$sSo16CGMutablePathRefa12CoreGraphicsE8addCurve2to8control18control29transformySo7CGPointV_A2JSo17CGAffineTransformVtF' \
        '_$sSo16CGMutablePathRefa12CoreGraphicsE8addLines7between9transformySaySo7CGPointVG_So17CGAffineTransformVtF' \
        '_$sSo16CGMutablePathRefa12CoreGraphicsE12addQuadCurve2to7control9transformySo7CGPointV_AISo17CGAffineTransformVtF' \
        '_$sSo6CGRectVSH12CoreGraphicsMc' \
        '_$sSo6CGRectVSQ12CoreGraphicsMc' \
        '_$sSo9CGPathRefa12CoreGraphicsE4copy17strokingWithWidth7lineCap0I4Join10miterLimit9transformAbC7CGFloatV_So06CGLineJ0VSo0pK0VAKSo17CGAffineTransformVtF'; do
        if ! nm -gU "$_cg_bin" | grep -Fq " $_sym"; then
            gate_die "[$_arch] Missing required Swift symbol in CoreGraphics.framework: $_sym"
        fi
    done

    gate_info "[$_arch] Cross-compiling Swift CoreGraphics probe against EdenOS sysroot"
    _slice_arch="arm64"
    _swift_target="arm64-apple-macos15.0"
    _swift_extra=""
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _swift_target="x86_64-apple-macos15.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    xcrun swiftc -O -parse-as-library -target "$_swift_target" -sdk "$HOST_SDK" $_swift_extra \
        -c "$PROBE_SRC" -o "$_probe_obj"

    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" $_cc_extra \
        "$_probe_obj" \
        "$_cg_bin" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCore.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCoreFoundation.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftObjectiveC.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftFoundation.dylib" \
        "$EDEN_SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
        "$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -lobjc -lSystem -o "$_probe_bin"

    for _dep in \
        libswiftCore.dylib \
        libswiftCoreFoundation.dylib \
        libswift_Concurrency.dylib \
        libswiftDarwin.dylib \
        libswiftDispatch.dylib \
        libswiftObjectiveC.dylib \
        libswiftFoundation.dylib \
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
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-cg-swift-probe"
    cp -f "$SCRIPT_DIR/HB-APP-coteditor-cg-swift-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-cg-swift-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-cg-swift-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-cg-swift-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running Swift CoreGraphics parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-COTEDITOR-CG-SWIFT-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
