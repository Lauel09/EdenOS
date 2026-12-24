#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-corevideo-gate.sh -- APP-SHARED-COREVIDEO-1
# Differential parity gate for CoreVideo (CVBuffer, CVImageBuffer,
# CVPixelBuffer, CVPixelBufferPool) shared by firefox, iterm2,
# sublime-text, vlc, and vscodium.
#
# Usage:
#   sh tools/tests/HB-APP-shared-corevideo-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-shared-corevideo-probe}"
    OUT="/tmp/hb-app-shared-corevideo.out"
    ERR="/tmp/hb-app-shared-corevideo.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-SHARED-COREVIDEO-FAIL reason=missing_probe path=$PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-shared-corevideo|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || \
       ! grep -q "^CHECK iosurface_suite_ok: 1$" "$OUT" || \
       ! grep -q "^APP-SHARED-COREVIDEO-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-SHARED-COREVIDEO-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SHARED-COREVIDEO-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SHARED-COREVIDEO-PASS fails=0 crashes=0"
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

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SHARED-COREVIDEO-1"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
GATE_SYSROOT_OVERRIDE="${EDEN_SYSROOT:-}"
gate_init "APP-SHARED-COREVIDEO-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/corevideo/app_shared_corevideo_test.m"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

cross_compile_probe() {
    _arch="$1"
    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-shared-corevideo-probe"

    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    gate_info "[$_arch] Cross-compiling CoreVideo probe"
    # shellcheck disable=SC2086
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -Werror $_cc_extra \
        -framework CoreVideo -framework CoreFoundation -framework IOSurface \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"
}

# 1. Host macOS ground-truth oracle FIRST
gate_info "Running host macOS CoreVideo differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -O2 -Wall -Wextra -Werror -isysroot "$HOST_SDK" -framework CoreVideo -framework CoreFoundation -framework IOSurface
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APP-SHARED-COREVIDEO-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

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

    if [ "$_arch" != "arm64" ]; then
        gate_die "APP-SHARED-COREVIDEO-1 gate boots arm64 HVF only (refusing $_arch VM)"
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

guest_cmds = [
    "sh /usr/local/bin/HB-APP-shared-corevideo-gate.sh --guest",
    "echo APP_SHARED_COREVIDEO_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_COREVIDEO_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "FAIL ", "APP-SHARED-COREVIDEO-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SHARED-COREVIDEO-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SHARED-COREVIDEO-PASS" not in clean or "APP_SHARED_COREVIDEO_END_RC=0" not in clean:
    print(f"HB-APP-SHARED-COREVIDEO-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SHARED-COREVIDEO-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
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
    _probe_bin="$_outdir/HB-APP-shared-corevideo-probe"

    gate_info "[$_arch] Verifying CoreVideo binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreVideo.framework/Versions/A/CoreVideo"

    cross_compile_probe "$_arch"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-corevideo-probe"
    cp -f "$SCRIPT_DIR/HB-APP-shared-corevideo-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-corevideo-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-corevideo-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-corevideo-gate.sh"

    _timeout=180
    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_arch" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running CoreVideo parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"

    if grep -q "^CHECK iosurface_suite_ok: 1$" "$HOST_OUT"; then
        gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SHARED-COREVIDEO-1-$_arch"
    else
        gate_info "[$_arch] Host ran sandboxed (no IOSurface); diffing all host-verified CHECK keys against guest"
        _host_subset="$_outdir/host.subset.out"
        _eden_subset="$_outdir/eden.subset.out"
        /usr/bin/python3 - "$HOST_OUT" "$_outdir/eden.out" "$_host_subset" "$_eden_subset" <<'PY'
import sys

host_path, eden_path, host_out_path, eden_out_path = sys.argv[1:5]
host_keys = set()
host_lines = []
with open(host_path, "r", encoding="utf-8", errors="ignore") as f:
    for line in f:
        if line.startswith("CHECK iosurface_suite_ok:"):
            continue
        if line.startswith("CHECK ") and ":" in line:
            host_keys.add(line.split(":", 1)[0])
            host_lines.append(line)
        elif line.startswith(("FAILS=", "APP-SHARED-COREVIDEO-PROBE-DONE")):
            host_lines.append(line)
if not host_keys:
    sys.exit(1)
with open(host_out_path, "w", encoding="utf-8") as fout:
    fout.writelines(host_lines)
with open(eden_path, "r", encoding="utf-8", errors="ignore") as fin, \
     open(eden_out_path, "w", encoding="utf-8") as fout:
    for line in fin:
        if line.startswith("CHECK ") and ":" in line:
            if line.split(":", 1)[0] in host_keys:
                fout.write(line)
        elif line.startswith(("FAILS=", "APP-SHARED-COREVIDEO-PROBE-DONE")):
            fout.write(line)
PY
        gate_diff_compare "$_host_subset" "$_eden_subset" "APP-SHARED-COREVIDEO-1-$_arch"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
