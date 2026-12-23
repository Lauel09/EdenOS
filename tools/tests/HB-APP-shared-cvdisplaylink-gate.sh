#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-cvdisplaylink-gate.sh -- APP-SHARED-CVDISPLAYLINK-1
# Differential parity, concurrency, and self-stop deadlock gate for CoreVideo
# CVDisplayLink APIs shared by firefox, vscodium, iterm2, and sublime-text.
#
# Usage:
#   sh tools/tests/HB-APP-shared-cvdisplaylink-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-shared-cvdisplaylink-probe}"
    OUT="/tmp/hb-app-shared-cvdisplaylink.out"
    ERR="/tmp/hb-app-shared-cvdisplaylink.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-SHARED-CVDISPLAYLINK-FAIL reason=missing_probe path=$PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-shared-cvdisplaylink|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || \
       ! grep -q "^CHECK live_display_suite_ok: 1$" "$OUT" || \
       ! grep -q "^CHECK self_stop_in_callback_no_deadlock: 1$" "$OUT" || \
       ! grep -q "^APP-SHARED-CVDISPLAYLINK-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-SHARED-CVDISPLAYLINK-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SHARED-CVDISPLAYLINK-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SHARED-CVDISPLAYLINK-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# shellcheck source=tools/tests/lib/gate-common.sh
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SHARED-CVDISPLAYLINK-1"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
GATE_SYSROOT_OVERRIDE="${EDEN_SYSROOT:-}"
gate_init "APP-SHARED-CVDISPLAYLINK-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/corevideo/app_shared_cvdisplaylink_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

cross_compile_probe() {
    _arch="$1"
    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-shared-cvdisplaylink-probe"

    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    gate_info "[$_arch] Cross-compiling CVDisplayLink probe"
    # shellcheck disable=SC2086
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations $_cc_extra \
        -framework CoreVideo -framework CoreGraphics -framework CoreFoundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"
}

# 1. Host macOS ground-truth oracle FIRST
gate_info "Running host macOS CVDisplayLink differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -isysroot "$HOST_SDK" -framework CoreVideo -framework CoreGraphics -framework CoreFoundation
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APP-SHARED-CVDISPLAYLINK-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    for _a in arm64 amd64; do
        gate_arch_vars "$_a"
        gate_verify_bin "$_a" "$EDEN_SYSROOT/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo"
        cross_compile_probe "$_a"
    done
    gate_info "Host-only pass complete (FAILS=0)"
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
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", bios,
        "-drive", f"if=none,id=esp,format=raw,file={esp}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-rng-device",
        "-nic", "none",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
        "-serial", "stdio",
    ]
else:
    cmd = [
        qemu,
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-nic", "none",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-shared-cvdisplaylink-gate.sh --guest",
    "echo APP_SHARED_CVDISPLAYLINK_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_CVDISPLAYLINK_END_RC=(\d+)")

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
        p_term = getattr(proc, "terminate", None)
        if p_term:
            p_term()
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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "APP-SHARED-CVDISPLAYLINK-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SHARED-CVDISPLAYLINK-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SHARED-CVDISPLAYLINK-PASS" not in clean or "APP_SHARED_CVDISPLAYLINK_END_RC=0" not in clean:
    print(f"HB-APP-SHARED-CVDISPLAYLINK-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SHARED-CVDISPLAYLINK-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"
    if [ -n "$GATE_SYSROOT_OVERRIDE" ]; then
        EDEN_SYSROOT="$GATE_SYSROOT_OVERRIDE"
    fi

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-shared-cvdisplaylink-probe"

    gate_info "[$_arch] Verifying CoreVideo binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo"

    cross_compile_probe "$_arch"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-cvdisplaylink-probe"
    cp -f "$SCRIPT_DIR/HB-APP-shared-cvdisplaylink-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-cvdisplaylink-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-cvdisplaylink-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-cvdisplaylink-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running CVDisplayLink parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"

    if grep -q "^CHECK live_display_suite_ok: 1$" "$HOST_OUT"; then
        gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SHARED-CVDISPLAYLINK-1-$_arch"
    else
        gate_info "[$_arch] Host ran headless (no WindowServer); diffing all host-verified CHECK keys against guest"
        _eden_subset="$_outdir/eden.headless-subset.out"
        /usr/bin/python3 - "$HOST_OUT" "$_outdir/eden.out" "$_eden_subset" <<'PY'
import sys

host_path, eden_path, out_path = sys.argv[1:4]
host_keys = set()
with open(host_path, "r", encoding="utf-8", errors="ignore") as f:
    for line in f:
        if line.startswith("CHECK ") and ":" in line:
            host_keys.add(line.split(":", 1)[0])
if not host_keys:
    sys.exit(1)
with open(eden_path, "r", encoding="utf-8", errors="ignore") as fin, \
     open(out_path, "w", encoding="utf-8") as fout:
    for line in fin:
        if line.startswith("CHECK ") and ":" in line:
            if line.split(":", 1)[0] in host_keys:
                fout.write(line)
        elif line.startswith(("FAILS=", "APP-SHARED-CVDISPLAYLINK-PROBE-DONE")):
            fout.write(line)
PY
        gate_diff_compare "$HOST_OUT" "$_eden_subset" "APP-SHARED-CVDISPLAYLINK-1-$_arch"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
