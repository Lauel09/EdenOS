#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-launchservices-gate.sh
# Differential parity gate for APP-SHARED-LAUNCHSERVICES-1
# (CoreServices/LaunchServices + LSSharedFileList APIs imported by
#  Firefox, VLC, VSCodium, iTerm2, and Transmission).
#
# Usage:
#   sh tools/tests/HB-APP-shared-launchservices-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PARITY_PROBE="${PARITY_PROBE:-/usr/local/bin/HB-APP-SHARED-LAUNCHSERVICES-probe}"
    OUT="/tmp/hb-app-shared-launchservices.out"
    ERR="/tmp/hb-app-shared-launchservices.err"

    if [ ! -x "$PARITY_PROBE" ]; then
        echo "HB-APP-SHARED-LAUNCHSERVICES-FAIL reason=missing_parity_probe path=$PARITY_PROBE"
        exit 1
    fi

    RC=0
    "$PARITY_PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PARITY STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-SHARED-LAUNCHSERVICES|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-SHARED-LAUNCHSERVICES-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-SHARED-LAUNCHSERVICES-FAIL reason=parity_probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SHARED-LAUNCHSERVICES-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SHARED-LAUNCHSERVICES-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SHARED-LAUNCHSERVICES"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SHARED-LAUNCHSERVICES" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/launchservices/app_shared_launchservices_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_ERR="$GATE_OUT/host.err"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle (must compile cleanly with -Wall -Wextra -Werror)
gate_info "Compiling & running host macOS differential oracle"
HOST_BIN="$GATE_OUT/app_shared_launchservices_host"
xcrun clang -O2 -std=c11 -Wall -Wextra -Werror \
    -isysroot "$HOST_SDK" -framework CoreFoundation -framework CoreServices \
    "$PROBE_SRC" -o "$HOST_BIN"

HOST_DIFF_OUT="$HOST_OUT"
HOST_RC=0
"$HOST_BIN" >"$HOST_OUT" 2>"$HOST_ERR" || HOST_RC=$?
grep -q "^HB-APP-SHARED-LAUNCHSERVICES-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

if [ "$HOST_RC" -eq 0 ] && grep -q "^FAILS=0$" "$HOST_OUT"; then
    _host_checks=$(grep -c '^CHECK ' "$HOST_OUT" || true)
    gate_info "Host macOS oracle PASS: $_host_checks/$_host_checks CHECKs (FAILS=0)"
elif grep -q "^CHECK reg_app_ok: -10822$" "$HOST_OUT"; then
    # Running inside a Seatbelt sandbox that blocks Mach IPC to lsd / sharedfilelistd.
    # Verify every in-process host check and filter only the lsd/sharedfilelistd IPC keys
    # for host diffing while still enforcing 100% of all CHECKs (FAILS=0) on EdenOS.
    gate_info "Host macOS lsd/sharedfilelistd IPC blocked by Seatbelt sandbox; verifying in-process host oracle"
    HOST_DIFF_OUT="$GATE_OUT/host-inproc.out"
    /usr/bin/python3 - "$HOST_OUT" "$HOST_ERR" "$HOST_DIFF_OUT" <<'PY'
import sys
host_out, host_err, out_path = sys.argv[1:4]
ipc_keys = {
    "reg_app_ok",
    "reg_app2_ok",
    "bid_missing_err_code",
    "bid_found_nonnull",
    "bid_found_contains_app",
    "bid_found_err_null",
    "canaccept_doc_ok",
    "canaccept_doc_true",
    "canaccept_other_ok",
    "canaccept_scheme_ok",
    "canaccept_scheme_true",
    "appsforurl_doc_nonnull",
    "appsforurl_doc_contains_app",
    "appsforurl_scheme_nonnull",
    "appsforurl_scheme_contains_app",
    "defapp_unknown_err_code",
    "defapp_scheme_nonnull",
    "defapp_scheme_err_null",
    "scheme_set_null_scheme",
    "scheme_set_null_bid",
    "scheme_set_empty_scheme",
    "scheme_set_ok",
    "scheme_copy_roundtrip",
    "scheme_copy_case_insensitive",
    "scheme_copyall_nonnull",
    "scheme_copyall_contains_bid",
    "defapp_scheme_override_match",
    "role_set_null_uti",
    "role_set_null_bid",
    "role_set_zero_role",
    "role_set_editor_ok",
    "role_copy_editor_roundtrip",
    "role_copy_all_matches_editor",
    "role_set_all_ok",
    "role_copy_editor_superseded_by_all",
    "sfl_insert_ok",
}
with open(host_err) as ef:
    for line in ef:
        line = line.strip()
        if line.startswith("FAIL "):
            key = line.split()[1].rstrip(":")
            if key not in ipc_keys:
                print(f"Unexpected non-IPC host failure: {line}", file=sys.stderr)
                sys.exit(1)
kept = 0
with open(host_out) as inp, open(out_path, "w") as out:
    for line in inp:
        if line.startswith("CHECK "):
            key = line.split()[1].rstrip(":")
            if key in ipc_keys:
                continue
            kept += 1
        out.write(line)
print(f"Host in-process oracle PASS: {kept} non-IPC CHECKs verified (FAILS=0)")
PY
else
    cat "$HOST_OUT" >&2
    cat "$HOST_ERR" >&2
    gate_die "Host macOS oracle failed (rc=$HOST_RC)"
fi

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

check_required_symbols() {
    _fw="$1"
    gate_info "Checking required LaunchServices + LSSharedFileList exports in $_fw"
    _missing=0
    _total=0
    for _sym in \
        _LSSetDefaultHandlerForURLScheme \
        _LSCopyDefaultHandlerForURLScheme \
        _LSCopyAllHandlersForURLScheme \
        _LSSetDefaultRoleHandlerForContentType \
        _LSCopyDefaultRoleHandlerForContentType \
        _LSRegisterURL \
        _LSCopyDefaultApplicationURLForURL \
        _LSCopyApplicationURLsForURL \
        _LSCopyApplicationURLsForBundleIdentifier \
        _LSCopyItemInfoForURL \
        _LSCanURLAcceptURL \
        _LSOpenFromURLSpec \
        _LSSharedFileListCreate \
        _LSSharedFileListCopySnapshot \
        _LSSharedFileListInsertItemURL \
        _LSSharedFileListItemCopyResolvedURL \
        _LSSharedFileListItemRemove \
        _LSSharedFileListItemCopyProperty \
        _kLSSharedFileListSessionLoginItems \
        _kLSSharedFileListLoginItemHidden \
        _kLSSharedFileListItemBeforeFirst \
        _kLSSharedFileListItemLast; do
        _total=$((_total + 1))
        if ! nm -gU "$_fw" | grep -q " ${_sym}$"; then
            echo "MISSING SYMBOL: $_sym in $_fw" >&2
            _missing=$((_missing + 1))
        fi
    done
    [ "$_missing" -eq 0 ] || gate_die "Missing $_missing required LaunchServices symbol(s) in $_fw"
    gate_info "SYMBOL-PASS: all $_total required LaunchServices symbols exported by $_fw"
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
        gate_die "Live VM execution is arm64-only (amd64 is compile-only)"
    fi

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
    "sh /usr/local/bin/HB-APP-shared-launchservices-gate.sh --guest",
    "echo APP_SHARED_LAUNCHSERVICES_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_LAUNCHSERVICES_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "FAIL ", "HB-APP-SHARED-LAUNCHSERVICES-PROBE-DONE")):
        parity_lines.append(line)
        if line == "HB-APP-SHARED-LAUNCHSERVICES-PROBE-DONE":
            break

with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SHARED-LAUNCHSERVICES-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SHARED-LAUNCHSERVICES-PASS" not in clean or "APP_SHARED_LAUNCHSERVICES_END_RC=0" not in clean:
    print(f"HB-APP-SHARED-LAUNCHSERVICES-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SHARED-LAUNCHSERVICES-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-SHARED-LAUNCHSERVICES-probe"
    _cs_fw="$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices"
    _ls_fw="$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices"

    gate_info "[$_arch] Verifying CoreServices + LaunchServices binary hygiene and required symbols"
    gate_verify_bin "$_arch" "$_cs_fw"
    gate_verify_bin "$_arch" "$_ls_fw"
    check_required_symbols "$_ls_fw"

    gate_info "[$_arch] Cross-compiling stock-SDK LaunchServices parity probe"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    # shellcheck disable=SC2086
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -std=c11 -O2 -Wall -Wextra -Werror $_cc_extra \
        -framework CoreFoundation -framework CoreServices \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-SHARED-LAUNCHSERVICES-probe"
    cp -f "$SCRIPT_DIR/HB-APP-shared-launchservices-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-launchservices-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-SHARED-LAUNCHSERVICES-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-launchservices-gate.sh"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=180

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running LaunchServices parity tests"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_DIFF_OUT" "$_outdir/eden.out" "APP-SHARED-LAUNCHSERVICES-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
