#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P1-LIVE-50-transient-blanking-gate.sh
# Regression gate for P1-LIVE-50 (QA-105: AppKit transient full-body blanking on
# focus/tab/unlock/cold-launch):
#   - _appkit_window_copy_staging_pixels bounds, stride & pixel integrity
#   - Offscreen staging surface isolation (live IOSurface untouched until flushWindow)
#   - Partial titlebar-only invalidation (_needsFullDisplay == NO) preserves body pixels
#   - Focus transitions (become/resign Key/Main) & setTitle: never wipe body pixels
#   - Cold-launch makeKeyAndOrderFront: paints & flushes without pointer movement
#   - Per-instance NSThemeFrame hover state never triggers full-frame invalidation
#
# Usage:
#   sh tools/tests/HB-P1-LIVE-50-transient-blanking-gate.sh [--arch arm64] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-P1-LIVE-50-transient-blanking-probe}"
    OUT="/tmp/hb-p1-live-50-transient-blanking.out"
    ERR="/tmp/hb-p1-live-50-transient-blanking.err"

    if [ ! -x "$PROBE" ]; then
        echo "P1-LIVE-50-TRANSIENT-BLANKING-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    UNCAUGHT=$(grep -c "EDEN-UNCAUGHT\|unrecognized selector" "$ERR" 2>/dev/null || true)

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-P1-LIVE-50|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^P1-LIVE-50-TRANSIENT-BLANKING-PROBE-DONE$" "$OUT"; then
        echo "P1-LIVE-50-TRANSIENT-BLANKING-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$UNCAUGHT" -ne 0 ] || [ "$CRASHES" -ne 0 ]; then
        echo "P1-LIVE-50-TRANSIENT-BLANKING-FAIL reason=runtime_errors uncaught=$UNCAUGHT crashes=$CRASHES"
        exit 1
    fi

    echo "P1-LIVE-50-TRANSIENT-BLANKING-PASS rc=0 crashes=0"
    exit 0
}

for _arg in "$@"; do
    if [ "$_arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "P1-LIVE-50-transient-blanking" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/unittests/appkit/p1_live50_transient_blanking_test.m"
[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

run_qemu_probe() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="${5:-180}"

    python3 - "$_arch" "$_esp" "$_hfs" "$_outdir" "$_timeout" "$GATE_ROOT" << 'PY'
import os, re, select, shutil, subprocess, sys, time

arch, esp, hfs, outdir, timeout_s, repo_root = sys.argv[1:7]
timeout = int(timeout_s)

def find_qemu(name):
    p = shutil.which(name)
    if p:
        return p
    brew = shutil.which("brew")
    if brew:
        try:
            bp = subprocess.check_output([brew, "--prefix"], text=True).strip()
            cand = os.path.join(bp, "bin", name)
            if os.path.isfile(cand):
                return cand
        except Exception:
            pass
    for d in ("/usr/local/bin", "/usr/bin"):
        cand = os.path.join(d, name)
        if os.path.isfile(cand):
            return cand
    return None

def find_bios():
    cands = [
        os.path.join(repo_root, "tools/qemu/QEMU_EFI.fd"),
    ]
    brew = shutil.which("brew")
    if brew:
        try:
            bp = subprocess.check_output([brew, "--prefix"], text=True).strip()
            cands.append(os.path.join(bp, "share/qemu/edk2-aarch64-code.fd"))
        except Exception:
            pass
    cands.append("/usr/local/share/qemu/edk2-aarch64-code.fd")
    for c in cands:
        if os.path.isfile(c):
            return c
    return None

qemu = find_qemu("qemu-system-aarch64")
bios = find_bios()
if not qemu or not bios:
    print(f"P1-LIVE-50-GATE-FAIL reason=missing_qemu_or_bios qemu={qemu} bios={bios}", file=sys.stderr)
    sys.exit(1)

serial_path = os.path.join(outdir, "serial.log")
clean_path = os.path.join(outdir, "serial.clean.log")
qerr_path = os.path.join(outdir, "qemu.err")

cmd = [
    qemu,
    "-M", "virt,highmem=on",
    "-accel", "hvf",
    "-cpu", "host",
    "-smp", "4",
    "-m", "2048",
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
    "sh /usr/local/bin/HB-P1-LIVE-50-transient-blanking-gate.sh --guest",
    "echo P1_LIVE_50_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"P1_LIVE_50_END_RC=(\d+)")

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

for line in clean.splitlines():
    if line.startswith(("PASS:", "FAIL:", "PASSES=", "FAILS=", "P1-LIVE-50-")):
        print(f"  [{arch}] {line}")

elapsed = time.monotonic() - start
if not done:
    print(f"P1-LIVE-50-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "P1-LIVE-50-TRANSIENT-BLANKING-PASS" not in clean or "P1_LIVE_50_END_RC=0" not in clean:
    print(f"P1-LIVE-50-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"P1-LIVE-50-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "P1-LIVE-50 gate is arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-P1-LIVE-50-transient-blanking-probe"

    gate_info "[$_arch] Verifying AppKit.framework binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

    gate_info "[$_arch] Cross-compiling P1-LIVE-50 probe binary"
    "$GATE_TC/usr/bin/clang" -arch arm64 --target=aarch64-apple-darwin -O2 -Wall \
        -Wno-deprecated-declarations -Wno-missing-method-return-type \
        -Wno-ignored-pragmas -Wno-nullability-completeness -Wno-incompatible-sysroot \
        --sysroot="$EDEN_SDK" -mmacos-version-min=10.15 \
        --ld-path="$GATE_TC/usr/bin/ld64" \
        -I"$GATE_ROOT" -I"$GATE_ROOT/Frameworks" -I"$GATE_ROOT/PrivateFrameworks" \
        -isystem "$EDEN_SYSROOT/usr/include" \
        -L"$EDEN_SDK/usr/lib/system" -L"$EDEN_SYSROOT/usr/lib" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/PrivateFrameworks" \
        -Wl,-syslibroot,"$EDEN_SYSROOT" -L"$EDEN_SYSROOT/usr/lib/swift" \
        "$PROBE_SRC" \
        -framework AppKit -framework IOSurface -framework CoreGraphics \
        -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem \
        -o "$_probe_bin"
    chmod 755 "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-P1-LIVE-50-transient-blanking-probe"
    cp -f "$SCRIPT_DIR/HB-P1-LIVE-50-transient-blanking-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-P1-LIVE-50-transient-blanking-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-P1-LIVE-50-transient-blanking-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-P1-LIVE-50-transient-blanking-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running P1-LIVE-50 transient blanking probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    echo "EVIDENCE: $_outdir/serial.clean.log"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
