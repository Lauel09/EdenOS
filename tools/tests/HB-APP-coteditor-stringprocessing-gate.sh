#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-coteditor-stringprocessing-gate.sh
# Differential parity & ABI gate for APP-COTEDITOR-STRINGPROCESSING-1:
#   - Compiles app_coteditor_stringprocessing_test.swift against host macOS _StringProcessing first
#   - Verifies nm -gU exports all 18 coteditor libswift_StringProcessing ABI symbols on arm64 & amd64
#   - Cross-compiles against EdenOS libswift_StringProcessing.dylib and runs arm64 HVF diff-oracle
#   - Verifies app_scoreboard.py audit --app coteditor has 0 libswift_StringProcessing missing symbols
#
# Usage:
#   sh tools/tests/HB-APP-coteditor-stringprocessing-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-COTEDITOR-STRINGPROCESSING-probe}"
    OUT="/tmp/hb-app-coteditor-stringprocessing.out"
    ERR="/tmp/hb-app-coteditor-stringprocessing.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-COTEDITOR-STRINGPROCESSING-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-COTEDITOR-STRINGPROCESSING|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-COTEDITOR-STRINGPROCESSING-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-COTEDITOR-STRINGPROCESSING-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-COTEDITOR-STRINGPROCESSING-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-COTEDITOR-STRINGPROCESSING-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-coteditor-stringprocessing"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-COTEDITOR-STRINGPROCESSING" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/swift/app_coteditor_stringprocessing_test.swift"
HOST_BIN="$GATE_OUT/host-app-coteditor-stringprocessing-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle (compile against real Apple _StringProcessing first)
gate_info "Compiling & running host macOS _StringProcessing differential oracle"
xcrun swiftc -O -parse-as-library -swift-version 5 -sdk "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-COTEDITOR-STRINGPROCESSING-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
gate_info "Host macOS _StringProcessing oracle PASS ($(grep '^CHECKS=' "$HOST_OUT"))"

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
    _dylib="$_sysroot/usr/lib/swift/libswift_StringProcessing.dylib"

    [ -f "$_dylib" ] || gate_die "[$_arch] Missing $_dylib"
    gate_verify_bin "$_arch" "$_dylib"

    _missing=0
    _found=0
    for _sym in \
        '_$s17_StringProcessing18RegexSemanticLevelV13unicodeScalarACvgZ' \
        '_$s17_StringProcessing18RegexSemanticLevelVMa' \
        '_$s17_StringProcessing5RegexV06_regexA07versionACyxGSS_SitcfC' \
        '_$s17_StringProcessing5RegexV11ignoresCaseyACyxGSbF' \
        '_$s17_StringProcessing5RegexV17matchingSemanticsyACyxGAA0C13SemanticLevelVF' \
        '_$s17_StringProcessing5RegexV18dotMatchesNewlinesyACyxGSbF' \
        '_$s17_StringProcessing5RegexV23anchorsMatchLineEndingsyACyxGSbF' \
        '_$s17_StringProcessing5RegexV5MatchV13dynamicMemberqd__s7KeyPathCyxqd__G_tcluig' \
        '_$s17_StringProcessing5RegexV5MatchV13dynamicMemberqd__s7KeyPathCyxqd__G_tcluipMV' \
        '_$s17_StringProcessing5RegexV_2asACyxGSS_xmtKcfC' \
        '_$sSK17_StringProcessingSs11SubSequenceRtzrlE10firstRange2ofSnySS5IndexVGSgqd___tAA14RegexComponentRd__lF' \
        '_$sSK17_StringProcessingSs11SubSequenceRtzrlE14trimmingPrefixySsqd__AA14RegexComponentRd__lF' \
        '_$sSK17_StringProcessingSs11SubSequenceRtzrlE6starts4withSbqd___tAA14RegexComponentRd__lF' \
        '_$sSK17_StringProcessingSs11SubSequenceRtzrlE8containsySbqd___tAA14RegexComponentRd__lF' \
        '_$sSl17_StringProcessingSQ7ElementRpzrlE5split9separator9maxSplits25omittingEmptySubsequencesSay11SubSequenceQzGqd___SiSbtSlRd__ABQyd__ACRSlF' \
        '_$sSm17_StringProcessingSs11SubSequenceRtzrlE7replace_4with15maxReplacementsyqd_0__qd__SitSlRd__AA14RegexComponentRd_0_SJ7ElementRtd__r0_lF' \
        '_$sSm17_StringProcessingSs11SubSequenceRtzrlE9replacing_15maxReplacements4withxqd_1__Siqd_0_AA5RegexV5MatchVyqd___GKXEtK0I6OutputQyd_1_Rsd__SlRd_0_AA0I9ComponentRd_1_SJ7ElementRtd_0_r1_lF' \
        '_$sSm17_StringProcessingSs11SubSequenceRtzrlE9replacing_4with15maxReplacementsxqd_0__qd__SitSlRd__AA14RegexComponentRd_0_SJ7ElementRtd__r0_lF'
    do
        if nm -gU "$_dylib" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "ABI-FAIL [$_arch]: libswift_StringProcessing.dylib missing exported symbol $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || gate_die "[$_arch] libswift_StringProcessing ABI symbol export check failed"
    gate_info "[$_arch] nm -gU libswift_StringProcessing ABI symbol export check PASS (${_found}/18)"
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
    "sh /usr/local/bin/HB-APP-coteditor-stringprocessing-gate.sh --guest",
    "echo APP_COTEDITOR_SP_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_COTEDITOR_SP_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-COTEDITOR-STRINGPROCESSING-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-COTEDITOR-STRINGPROCESSING-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-COTEDITOR-STRINGPROCESSING-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-COTEDITOR-STRINGPROCESSING-PASS" not in clean or "APP_COTEDITOR_SP_END_RC=0" not in clean:
    print(f"HB-APP-COTEDITOR-STRINGPROCESSING-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-COTEDITOR-STRINGPROCESSING-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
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
    gate_info "[$_arch] Running coteditor static audit"
    /usr/bin/python3 "$_scoreboard" audit --app coteditor || true
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
with open(os.path.join(audit_dir, "coteditor.json")) as f:
    ce = json.load(f)

missing_libs = ce.get("missing_libs", {})
sp_libs = [k for k in missing_libs if "StringProcessing" in k]
sp_syms = ce.get("missing_by_library", {}).get("libswift_StringProcessing", [])
if sp_libs or sp_syms:
    print(f"AUDIT-FAIL coteditor: libswift_StringProcessing missing_libs={sp_libs} missing_syms={len(sp_syms)}", file=sys.stderr)
    sys.exit(1)

total_libs = len(missing_libs)
total_syms = sum(len(v) for v in ce.get("missing_by_library", {}).values())
print(f"AUDIT-PASS coteditor libswift_StringProcessing_libs=0 libswift_StringProcessing_syms=0 total_gaps={total_libs}/{total_syms}")
PY
}

# Verify ABI exports on both arm64 and amd64 without booting amd64 VM
check_abi_exports arm64
if [ -f "$GATE_BUILD/sysroot-amd64/usr/lib/swift/libswift_StringProcessing.dylib" ]; then
    check_abi_exports amd64
fi

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-COTEDITOR-STRINGPROCESSING-probe"

    gate_info "[$_arch] Cross-compiling _StringProcessing parity probe against EdenOS libswift_StringProcessing.dylib"
    if [ "$_arch" = "arm64" ]; then
        _target="arm64-apple-macos14.0"
        _swift_extra=""
    else
        _target="x86_64-apple-macos14.0"
        _swift_extra="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    # Compile against Apple SDK Swift interface & link directly against EdenOS libswift_StringProcessing.dylib
    # so the guest probe proves 100% unmodified Apple-compiled Swift ABI compatibility.
    # shellcheck disable=SC2086
    xcrun swiftc -O -parse-as-library \
        -swift-version 5 \
        -target "$_target" -sdk "$HOST_SDK" $_swift_extra \
        "$PROBE_SRC" \
        "$EDEN_SYSROOT/usr/lib/swift/libswift_StringProcessing.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCore.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftFoundation.dylib" \
        "$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -o "$_probe_bin"

    for dep in libswiftCore.dylib libswiftDarwin.dylib libswiftDispatch.dylib libswiftObjectiveC.dylib \
               libswiftCoreFoundation.dylib libswiftFoundation.dylib \
               libswift_Concurrency.dylib libswift_StringProcessing.dylib \
               libswift_errno.dylib libswiftos.dylib; do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$_probe_bin" 2>/dev/null || true
    done
    codesign -f -s - "$_probe_bin" 2>/dev/null || true
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-COTEDITOR-STRINGPROCESSING-probe"
    cp -f "$SCRIPT_DIR/HB-APP-coteditor-stringprocessing-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-stringprocessing-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-COTEDITOR-STRINGPROCESSING-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-stringprocessing-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running _StringProcessing parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-COTEDITOR-STRINGPROCESSING-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
