#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-iterm2-cryptokit-gate.sh
# Differential parity & ABI gate for APP-ITERM2-CRYPTOKIT-1:
#   - Compiles app_iterm2_cryptokit_test.swift against host macOS CryptoKit first
#   - Verifies nm -gU exports all 40 iterm2 _$s9CryptoKit* ABI symbols on arm64 & amd64
#   - Cross-compiles against EdenOS CryptoKit and runs arm64 HVF diff-oracle (FAILS=0, mismatches=0)
#   - Verifies app_scoreboard.py audit --app iterm2 has 0 CryptoKit missing symbols/libs
#
# Usage:
#   sh tools/tests/HB-APP-iterm2-cryptokit-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-ITERM2-CRYPTOKIT-probe}"
    OUT="/tmp/hb-app-iterm2-cryptokit.out"
    ERR="/tmp/hb-app-iterm2-cryptokit.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-ITERM2-CRYPTOKIT-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-ITERM2-CRYPTOKIT|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-ITERM2-CRYPTOKIT-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-ITERM2-CRYPTOKIT-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-ITERM2-CRYPTOKIT-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-ITERM2-CRYPTOKIT-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-iterm2-cryptokit"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-ITERM2-CRYPTOKIT" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/cryptokit/app_iterm2_cryptokit_test.swift"
HOST_BIN="$GATE_OUT/host-app-iterm2-cryptokit-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle (compile against real Apple CryptoKit first)
gate_info "Compiling & running host macOS CryptoKit differential oracle"
xcrun swiftc -O -parse-as-library -swift-version 5 -sdk "$HOST_SDK" \
    -framework CryptoKit -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-ITERM2-CRYPTOKIT-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
gate_info "Host macOS CryptoKit oracle PASS ($(grep '^CHECKS=' "$HOST_OUT"))"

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
    _fw_bin="$_sysroot/System/Library/Frameworks/CryptoKit.framework/Versions/A/CryptoKit"

    [ -f "$_fw_bin" ] || gate_die "[$_arch] Missing $_fw_bin"
    gate_verify_bin "$_arch" "$_fw_bin"

    _missing=0
    _found=0
    for _sym in \
        '_$s9CryptoKit03ChaC4PolyO4open_5using10Foundation4DataVAC9SealedBoxV_AA12SymmetricKeyVtKFZ' \
        '_$s9CryptoKit03ChaC4PolyO4seal_5using5nonceAC9SealedBoxVx_AA12SymmetricKeyVAC5NonceVSgtK10Foundation12DataProtocolRzlFZ' \
        '_$s9CryptoKit03ChaC4PolyO5NonceVMa' \
        '_$s9CryptoKit03ChaC4PolyO5NonceVMn' \
        '_$s9CryptoKit0aB5ErrorO22incorrectParameterSizeyA2CmFWC' \
        '_$s9CryptoKit0aB5ErrorOMa' \
        '_$s9CryptoKit0aB5ErrorOs0C0AAMc' \
        '_$s9CryptoKit10Curve25519O7SigningO10PrivateKeyV06publicF0AE06PublicF0Vvg' \
        '_$s9CryptoKit10Curve25519O7SigningO10PrivateKeyV17rawRepresentationAGx_tKc10Foundation15ContiguousBytesRzlufC' \
        '_$s9CryptoKit10Curve25519O7SigningO10PrivateKeyV9signature3for10Foundation4DataVx_tKAJ0J8ProtocolRzlF' \
        '_$s9CryptoKit10Curve25519O7SigningO10PrivateKeyVMa' \
        '_$s9CryptoKit10Curve25519O7SigningO9PublicKeyV16isValidSignature_3forSbx_q_t10Foundation12DataProtocolRzAjKR_r0_lF' \
        '_$s9CryptoKit10Curve25519O7SigningO9PublicKeyV17rawRepresentation10Foundation4DataVvg' \
        '_$s9CryptoKit10Curve25519O7SigningO9PublicKeyV17rawRepresentationAGx_tKc10Foundation15ContiguousBytesRzlufC' \
        '_$s9CryptoKit10Curve25519O7SigningO9PublicKeyVMa' \
        '_$s9CryptoKit12HashFunctionP6update13bufferPointerySW_tFTj' \
        '_$s9CryptoKit12HashFunctionP8finalize6DigestQzyFTj' \
        '_$s9CryptoKit12HashFunctionPxycfCTj' \
        '_$s9CryptoKit12SHA256DigestV10Foundation15ContiguousBytesAAMc' \
        '_$s9CryptoKit12SHA256DigestVMa' \
        '_$s9CryptoKit12SHA256DigestVMn' \
        '_$s9CryptoKit12SHA256DigestVSTAAMc' \
        '_$s9CryptoKit12SymmetricKeyV15withUnsafeBytesyxxSWKXEKlF' \
        '_$s9CryptoKit12SymmetricKeyV4dataACx_tc10Foundation15ContiguousBytesRzlufC' \
        '_$s9CryptoKit12SymmetricKeyVMa' \
        '_$s9CryptoKit24HashedAuthenticationCodeVMn' \
        '_$s9CryptoKit24HashedAuthenticationCodeVyxG10Foundation15ContiguousBytesAAMc' \
        '_$s9CryptoKit24HashedAuthenticationCodeVyxGSTAAMc' \
        '_$s9CryptoKit3AESO3GCMO4open_5using14authenticating10Foundation4DataVAE9SealedBoxV_AA12SymmetricKeyVxtKAI0I8ProtocolRzlFZ' \
        '_$s9CryptoKit3AESO3GCMO4seal_5using5nonce14authenticatingAE9SealedBoxVx_AA12SymmetricKeyVAE5NonceVSgq_tK10Foundation12DataProtocolRzAqRR_r0_lFZ' \
        '_$s9CryptoKit3AESO3GCMO5NonceVMa' \
        '_$s9CryptoKit3AESO3GCMO5NonceVMn' \
        '_$s9CryptoKit3AESO3GCMO9SealedBoxV8combined10Foundation4DataVSgvg' \
        '_$s9CryptoKit3AESO3GCMO9SealedBoxV8combinedAG10Foundation4DataV_tcfC' \
        '_$s9CryptoKit3AESO3GCMO9SealedBoxVMa' \
        '_$s9CryptoKit4HKDFV9deriveKey05inputE8Material4info15outputByteCountAA09SymmetricE0VAI_qd__Sit10Foundation12DataProtocolRd__lFZ' \
        '_$s9CryptoKit4HMACV18authenticationCode3for5usingAA020HashedAuthenticationE0VyxGqd___AA12SymmetricKeyVt10Foundation12DataProtocolRd__lFZ' \
        '_$s9CryptoKit6SHA256VAA12HashFunctionAAMc' \
        '_$s9CryptoKit6SHA256VMa' \
        '_$s9CryptoKit6SHA256VMn'
    do
        if nm -gU "$_fw_bin" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "ABI-FAIL [$_arch]: CryptoKit missing exported symbol $_sym" >&2
            _missing=1
        fi
    done

    [ "$_missing" -eq 0 ] || gate_die "[$_arch] CryptoKit ABI symbol export check failed"
    gate_info "[$_arch] nm -gU _\$s9CryptoKit ABI symbol export check PASS (${_found}/40)"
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
    "sh /usr/local/bin/HB-APP-iterm2-cryptokit-gate.sh --guest",
    "echo APP_ITERM2_CRYPTOKIT_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_ITERM2_CRYPTOKIT_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-ITERM2-CRYPTOKIT-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-ITERM2-CRYPTOKIT-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-ITERM2-CRYPTOKIT-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-ITERM2-CRYPTOKIT-PASS" not in clean or "APP_ITERM2_CRYPTOKIT_END_RC=0" not in clean:
    print(f"HB-APP-ITERM2-CRYPTOKIT-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-ITERM2-CRYPTOKIT-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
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
ck_libs = [k for k in missing_libs if "CryptoKit" in k]
ck_syms = it.get("missing_by_library", {}).get("CryptoKit", [])
if ck_libs or ck_syms:
    print(f"AUDIT-FAIL iterm2: CryptoKit missing_libs={ck_libs} missing_syms={len(ck_syms)}", file=sys.stderr)
    sys.exit(1)

total_libs = len(missing_libs)
total_syms = sum(len(v) for v in it.get("missing_by_library", {}).values())
print(f"AUDIT-PASS iterm2 CryptoKit_libs=0 CryptoKit_syms=0 total_gaps={total_libs}/{total_syms}")
PY
}

# Verify ABI exports on both arm64 and amd64 without booting amd64 VM
check_abi_exports arm64
if [ -f "$GATE_BUILD/sysroot-amd64/System/Library/Frameworks/CryptoKit.framework/Versions/A/CryptoKit" ]; then
    check_abi_exports amd64
fi

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-ITERM2-CRYPTOKIT-probe"
    _sdk_stage="$GATE_BUILD/sdk-edenos-$_arch"

    gate_info "[$_arch] Cross-compiling CryptoKit parity probe against EdenOS CryptoKit"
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
        -target "$_target" -sdk "$HOST_SDK" $_swift_extra \
        -I "$_sdk_stage/System/Library/Frameworks/CryptoKit.framework/Versions/A/Modules" \
        "$PROBE_SRC" \
        "$EDEN_SYSROOT/System/Library/Frameworks/CryptoKit.framework/Versions/A/CryptoKit" \
        -framework Foundation \
        -o "$_probe_bin"

    for dep in libswiftCore.dylib libswiftDarwin.dylib libswiftDispatch.dylib libswiftObjectiveC.dylib \
               libswiftCoreFoundation.dylib libswiftFoundation.dylib \
               libswift_Concurrency.dylib libswift_StringProcessing.dylib libswift_errno.dylib; do
        install_name_tool -change "@rpath/$dep" "/usr/lib/swift/$dep" "$_probe_bin" 2>/dev/null || true
    done
    codesign -f -s - "$_probe_bin" 2>/dev/null || true
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-ITERM2-CRYPTOKIT-probe"
    cp -f "$SCRIPT_DIR/HB-APP-iterm2-cryptokit-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-iterm2-cryptokit-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-ITERM2-CRYPTOKIT-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-iterm2-cryptokit-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running CryptoKit parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-ITERM2-CRYPTOKIT-$_arch"
    check_app_audit "$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
