#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APPKIT-window-tabbing-urlenumerator-gate.sh
# Differential parity gate for APP-FIREFOX-9:
#   - NSWindow (AutomaticWindowTabbing): +allowsAutomaticWindowTabbing,
#     +setAllowsAutomaticWindowTabbing:, +userTabbingPreference
#   - NSApplication -_isRunningAppModal
#   - NSWindow -contentLayoutRect (titled, borderless, fullSizeContentView)
#   - CFURLEnumerator recursive descent, SkipInvisibles, SkipDescendents,
#     descendent levels, and missing-directory error-then-end termination
#   - Host macOS differential oracle vs EdenOS arm64 HVF guest execution.
#
# Usage:
#   sh tools/tests/HB-APPKIT-window-tabbing-urlenumerator-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-firefox-9-launch-parity-probe}"
    OUT="/tmp/hb-app-firefox-9-launch-parity.out"
    ERR="/tmp/hb-app-firefox-9-launch-parity.err"

    if [ ! -x "$PROBE" ]; then
        echo "APP-FIREFOX-9-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" --ff9-arg1 --ff9-arg2 >"$OUT" 2>"$ERR" || RC=$?

    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR (tail) ---"
        tail -n 80 "$ERR" || true
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-firefox-9|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^APP-FIREFOX-9-PROBE-DONE$" "$OUT"; then
        echo "APP-FIREFOX-9-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "APP-FIREFOX-9-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "APP-FIREFOX-9-PASS fails=0 rc=0 crashes=0"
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

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-FIREFOX-9"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-FIREFOX-9" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/appkit/window_tabbing_urlenumerator_test.m"
HOST_OUT="$GATE_OUT/host.out"
HOST_ERR="$GATE_OUT/host.err"
HOST_BIN="$GATE_OUT/host_probe"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

find_tool() {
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
    gate_die "Required tool not found: $_bin"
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

gate_info "Building host macOS differential oracle"
xcrun clang -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -fobjc-arc -fobjc-exceptions -isysroot "$HOST_SDK" \
    -framework AppKit -framework CoreFoundation -framework Foundation \
    "$PROBE_SRC" -o "$HOST_BIN"

gate_info "Running host macOS differential oracle for APP-FIREFOX-9"
HOST_RC=0
"$HOST_BIN" --ff9-arg1 --ff9-arg2 >"$HOST_OUT" 2>"$HOST_ERR" || HOST_RC=$?
cat "$HOST_OUT"
if [ -s "$HOST_ERR" ]; then
    echo "--- HOST STDERR ---"
    cat "$HOST_ERR"
fi
[ "$HOST_RC" -eq 0 ] || gate_die "Host oracle exited rc=$HOST_RC (stderr=$HOST_ERR)"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS (stderr=$HOST_ERR)"
grep -q "^APP-FIREFOX-9-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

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
        _qemu=$(find_tool qemu-system-aarch64)
        _bios=$(find_edk2 edk2-aarch64-code.fd)
    else
        _qemu=$(find_tool qemu-system-x86_64)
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
        "-net", "none",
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
        "-net", "none",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-APPKIT-window-tabbing-urlenumerator-gate.sh --guest",
    "echo APP_FIREFOX_9_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_FIREFOX_9_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "APP-FIREFOX-9-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"APP-FIREFOX-9-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "APP-FIREFOX-9-PASS" not in clean or "APP_FIREFOX_9_END_RC=0" not in clean:
    print(f"APP-FIREFOX-9-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"APP-FIREFOX-9-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-firefox-9-launch-parity-probe"

    gate_info "[$_arch] Verifying AppKit & CoreFoundation binary hygiene"
    _cf_bin="$EDEN_SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    gate_verify_bin "$_arch" "$_cf_bin"
    nm -m "$_cf_bin" | grep -q 'indirect.*_OBJC_CLASS_\$_NSDictionary' \
        || gate_die "[$_arch] CoreFoundation missing cf-class-reexports (_OBJC_CLASS_\$_NSDictionary)"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

    gate_info "[$_arch] Cross-compiling stock-SDK APP-FIREFOX-9 parity probe"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    # shellcheck disable=SC2086
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -fobjc-arc -fobjc-exceptions $_cc_extra \
        -framework AppKit -framework CoreFoundation -framework Foundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-9-launch-parity-probe"
    cp -f "$SCRIPT_DIR/HB-APPKIT-window-tabbing-urlenumerator-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APPKIT-window-tabbing-urlenumerator-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-9-launch-parity-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APPKIT-window-tabbing-urlenumerator-gate.sh"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=240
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

    gate_info "[$_arch] Booting QEMU and running APP-FIREFOX-9 probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-FIREFOX-9-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
