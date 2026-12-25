#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-STAB-2d-nsurl-nil-gate.sh
# Differential parity gate for STAB-2d / APP-TRANSMISSION-11:
#   - Verifies NSURL initWithString:relativeToURL: and URLWithString:relativeToURL:
#     nil-input semantics against macOS host Foundation, NSDebugEnabled=YES
#     receiver-lifetime safety (no UAF/double-dealloc), and the Transmission
#     NSMutableURLRequest / NSSecureCoding call pattern.
#   - Builds the probe against the macOS host SDK first, then against the Eden
#     arm64 sysroot and runs it in the arm64 HVF VM (arm64 QEMU only).
#
# Usage:
#   sh tools/tests/HB-STAB-2d-nsurl-nil-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-STAB-2d-nsurl-nil-probe}"
    OUT="/tmp/hb-stab-2d-nsurl-nil.out"
    ERR="/tmp/hb-stab-2d-nsurl-nil.err"

    if [ ! -x "$PROBE" ]; then
        echo "STAB-2D-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?

    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR (tail) ---"
        tail -n 80 "$ERR" || true
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-STAB-2d|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^STAB-2D-NSURL-NIL-PROBE-DONE$" "$OUT" ||
        ! grep -q "^CHECK debug_init_nil_no_uaf: PASS$" "$OUT" ||
        ! grep -q "^CHECK debug_init_nil_rel_base_no_uaf: PASS$" "$OUT"; then
        echo "STAB-2D-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "STAB-2D-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "STAB-2D-PASS fails=0 rc=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-STAB-2d-nsurl-nil"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "STAB-2d-nsurl-nil" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/foundation/stab_2d_nsurl_nil_test.m"
HOST_OUT="$GATE_OUT/host.out"
HOST_ERR="$GATE_OUT/host.err"
HOST_BIN="$GATE_OUT/host_probe"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

resolve_qemu_arm64() {
    if [ -n "${EDEN_QEMU_BIN:-}" ] && [ -x "$EDEN_QEMU_BIN" ]; then
        echo "$EDEN_QEMU_BIN"
        return 0
    fi
    if command -v qemu-system-aarch64 >/dev/null 2>&1; then
        command -v qemu-system-aarch64
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/qemu-system-aarch64" ]; then
            echo "$_dir/qemu-system-aarch64"
            return 0
        fi
    done
    gate_die "Required tool not found: qemu-system-aarch64 (set EDEN_QEMU_BIN)"
}

resolve_edk2_arm64() {
    if [ -n "${EDEN_EDK2_FD:-}" ] && [ -f "$EDEN_EDK2_FD" ]; then
        echo "$EDEN_EDK2_FD"
        return 0
    fi
    if [ -n "${LADDER_FW:-}" ] && [ -f "$LADDER_FW" ]; then
        echo "$LADDER_FW"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/edk2-aarch64-code.fd" ]; then
            echo "$_dir/edk2-aarch64-code.fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: edk2-aarch64-code.fd (set EDEN_EDK2_FD)"
}

gate_info "Building host macOS differential oracle"
xcrun clang -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -Wno-nonnull \
    -fobjc-arc -fobjc-exceptions -isysroot "$HOST_SDK" \
    -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

gate_info "Running host macOS differential oracle for STAB-2d"
HOST_RC=0
"$HOST_BIN" >"$HOST_OUT" 2>"$HOST_ERR" || HOST_RC=$?
cat "$HOST_OUT"
if [ -s "$HOST_ERR" ]; then
    echo "--- HOST STDERR ---"
    cat "$HOST_ERR"
fi
[ "$HOST_RC" -eq 0 ] || gate_die "Host oracle exited rc=$HOST_RC (stderr=$HOST_ERR)"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS (stderr=$HOST_ERR)"
grep -q "^STAB-2D-NSURL-NIL-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
grep -q "^CHECK debug_init_nil_no_uaf: PASS$" "$HOST_OUT" || gate_die "Host oracle missing debug_init_nil_no_uaf PASS"
grep -q "^CHECK debug_init_nil_rel_base_no_uaf: PASS$" "$HOST_OUT" || gate_die "Host oracle missing debug_init_nil_rel_base_no_uaf PASS"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

run_qemu_probe_arm64() {
    _esp="$1"
    _hfs="$2"
    _outdir="$3"
    _timeout="$4"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _eden_out="$_outdir/eden.out"

    _qemu=$(resolve_qemu_arm64)
    _bios=$(resolve_edk2_arm64)

    /usr/bin/python3 - "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:10]
timeout = float(timeout_s)

cmd = [
    qemu,
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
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

guest_cmd = "sh /usr/local/bin/HB-STAB-2d-nsurl-nil-gate.sh --guest; echo STAB_2D_END_RC=$?"

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
login_time = 0.0
nudged = False
start = time.monotonic()
done = False
fatal_reason = None
end_re = re.compile(r"STAB_2D_END_RC=(\d+)")
login_re = re.compile(r"(?:^|\n)[^\n]*login:\s*", re.MULTILINE)
prompt_re = re.compile(r"(root@localhost|~ #|~#)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if "cannot mount root" in text or "panic(" in text:
                fatal_reason = "kernel_boot_failure"
                break
            if not logged_in and login_re.search(text):
                logged_in = True
                login_pos = len(text)
                login_time = time.monotonic()
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.4)
            elif logged_in and not sent_cmds and prompt_re.search(text[login_pos:]):
                sent_cmds = True
                time.sleep(0.5)
                proc.stdin.write((guest_cmd + "\n").encode("utf-8"))
                proc.stdin.flush()
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        elif logged_in and not sent_cmds and not nudged and (time.monotonic() - login_time > 5.0):
            nudged = True
            proc.stdin.write(b"\n")
            proc.stdin.flush()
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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "STAB-2D-", "--- PROBE STDERR", "Terminating app", "*** Terminating")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(l for l in probe_lines if not l.startswith(("--- PROBE STDERR", "Terminating app", "*** Terminating"))) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [arm64] {line}")

if fatal_reason:
    print(f"STAB-2D-GATE-FAIL [arm64] reason={fatal_reason} elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if not done:
    print(f"STAB-2D-GATE-FAIL [arm64] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "STAB-2D-PASS" not in clean or "STAB_2D_END_RC=0" not in clean:
    print(f"STAB-2D-GATE-FAIL [arm64] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"STAB-2D-QEMU-PASS [arm64] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arm64() {
    gate_arch_vars "arm64"

    _outdir="$GATE_OUT/arm64"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-STAB-2d-nsurl-nil-probe"

    gate_info "[arm64] Verifying Foundation.framework binary hygiene"
    gate_verify_bin "arm64" "$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"

    gate_info "[arm64] Compiling probe against Eden arm64 sysroot"
    "$GATE_TC/usr/bin/clang" -target aarch64-apple-darwin -arch arm64 -mmacosx-version-min=10.15 \
        -isysroot "$EDEN_SDK" \
        -iframework "$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" \
        -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -Wno-nonnull -Wno-incompatible-sysroot \
        -fobjc-arc -fobjc-exceptions -framework Foundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "arm64" "$_probe_bin"

    gate_info "[arm64] Staging probe into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-STAB-2d-nsurl-nil-probe"
    cp -f "$SCRIPT_DIR/HB-STAB-2d-nsurl-nil-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-STAB-2d-nsurl-nil-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-STAB-2d-nsurl-nil-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-STAB-2d-nsurl-nil-gate.sh"

    gate_info "[arm64] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[arm64] Booting QEMU HVF and running STAB-2d probe"
    run_qemu_probe_arm64 "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 240
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "STAB-2d-nsurl-nil-arm64"
}

for _a in $GATE_ARCHES; do
    case "$_a" in
        arm64) run_arm64 ;;
        amd64) gate_die "STAB-2d-nsurl-nil gate only runs on arm64 HVF (never boot amd64 VM)" ;;
    esac
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
