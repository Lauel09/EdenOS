#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-coteditor-swift-appkit-3-gate.sh
# Host-first + live arm64 HVF differential parity gate for APP-COTEDITOR-SWIFT-APPKIT-3
# (NSEvent.SpecialKey & NSEvent.specialKey for CotEditor 7.2.1).
#
# Usage:
#   sh tools/tests/HB-APP-coteditor-swift-appkit-3-gate.sh [--arch arm64] [--host-only] [--guest] [--selftest-monitor]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-COTEDITOR-SWIFT-APPKIT-3-probe}"
    OUT="/tmp/hb-app-coteditor-swift-appkit-3.out"
    ERR="/tmp/hb-app-coteditor-swift-appkit-3.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-COTEDITOR-SWIFT-APPKIT-3-FAIL reason=missing_probe path=$PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-COTEDITOR-SWIFT-APPKIT-3|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-COTEDITOR-SWIFT-APPKIT-3-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-COTEDITOR-SWIFT-APPKIT-3-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-COTEDITOR-SWIFT-APPKIT-3-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-COTEDITOR-SWIFT-APPKIT-3-PASS fails=0 crashes=0"
    exit 0
}

run_serial_monitor() {
    _mode="$1"
    _arch="$2"
    _qemu="$3"
    _bios="$4"
    _esp="$5"
    _hfs="$6"
    _outdir="$7"
    _timeout="$8"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"
    _eden_out="$_outdir/eden.out"

    /usr/bin/python3 - "$_mode" "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

mode, arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:12]
timeout = float(timeout_s)

if mode == "qemu":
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
elif mode == "selftest-mountroot":
    synthetic_stream = (
        "import sys, time\n"
        "sys.stdout.write('bsd_init: calling vfs_mountroot\\ncannot mount root, errno = 19\\n')\n"
        "sys.stdout.flush()\n"
        "time.sleep(0.15)\n"
        "sys.stdout.write('bsd_init: root mounted on retry\\nlogin: ')\n"
        "sys.stdout.flush()\n"
        "line = sys.stdin.readline()\n"
        "if line.strip() != 'root':\n"
        "    sys.exit(2)\n"
        "sys.stdout.write('root@localhost ~ # ')\n"
        "sys.stdout.flush()\n"
        "cmd_line = sys.stdin.readline()\n"
        "if not cmd_line:\n"
        "    sys.exit(3)\n"
        "sys.stdout.write(cmd_line)\n"
        "sys.stdout.write('CHECK selftest_mountroot_retry: PASS\\nCHECKS=1\\nFAILS=0\\nHB-APP-COTEDITOR-SWIFT-APPKIT-3-PROBE-DONE\\nHB-APP-COTEDITOR-SWIFT-APPKIT-3-PASS fails=0 crashes=0\\nAPP_COTEDITOR_SWIFT_APPKIT_3_END_RC=0\\n')\n"
        "sys.stdout.flush()\n"
        "time.sleep(0.5)\n"
    )
    cmd = [sys.executable, "-u", "-c", synthetic_stream]
elif mode == "selftest-panic":
    synthetic_panic = (
        "import sys, time\n"
        "sys.stdout.write('panic(cpu 0 caller 0xfffffe0007000000): synthetic test panic\\n')\n"
        "sys.stdout.flush()\n"
        "time.sleep(2.0)\n"
    )
    cmd = [sys.executable, "-u", "-c", synthetic_panic]
else:
    print(f"unknown monitor mode: {mode}", file=sys.stderr)
    sys.exit(2)

guest_cmd = (
    "sh /usr/local/bin/HB-APP-coteditor-swift-appkit-3-gate.sh --guest; "
    "echo APP_COTEDITOR_SWIFT_APPKIT_3_END_RC=$?"
)

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
login_time = 0.0
last_nudge = 0.0
start = time.monotonic()
done = False
boot_fail_reason = None
login_re = re.compile(r"(?:^|\n)login:\s*")
end_re = re.compile(r"APP_COTEDITOR_SWIFT_APPKIT_3_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        now = time.monotonic()
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and "panic(" in text:
                boot_fail_reason = "kernel_panic"
                time.sleep(0.5)
                break
            if not logged_in:
                m = login_re.search(text)
                if m:
                    logged_in = True
                    login_pos = m.end()
                    login_time = now
                    last_nudge = now
                    proc.stdin.write(b"root\n")
                    proc.stdin.flush()
                    time.sleep(0.5)
            elif not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(0.5)
                proc.stdin.write((guest_cmd + "\n").encode("utf-8"))
                proc.stdin.flush()
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        elif logged_in and not sent_cmds and (now - login_time >= 10.0) and (now - last_nudge >= 10.0):
            last_nudge = now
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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-COTEDITOR-SWIFT-APPKIT-3-PROBE-DONE")):
        probe_lines.append(line)
        if line == "HB-APP-COTEDITOR-SWIFT-APPKIT-3-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if boot_fail_reason:
    print(f"HB-APP-COTEDITOR-SWIFT-APPKIT-3-GATE-FAIL [{arch}] reason={boot_fail_reason} elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if not done:
    print(f"HB-APP-COTEDITOR-SWIFT-APPKIT-3-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-COTEDITOR-SWIFT-APPKIT-3-PASS" not in clean or "APP_COTEDITOR_SWIFT_APPKIT_3_END_RC=0" not in clean:
    print(f"HB-APP-COTEDITOR-SWIFT-APPKIT-3-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-COTEDITOR-SWIFT-APPKIT-3-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_selftest_monitor() {
    _st_dir=$(mktemp -d "${TMPDIR:-/tmp}/eden-selftest-coteditor-appkit-3.XXXXXX")
    trap 'rm -rf "$_st_dir"' EXIT INT TERM
    _mr_dir="$_st_dir/mountroot"
    _pn_dir="$_st_dir/panic"
    mkdir -p "$_mr_dir" "$_pn_dir"

    _fails=0
    echo "=== SELFTEST 1: recoverable cannot mount root -> login -> probe ==="
    _mr_rc=0
    run_serial_monitor "selftest-mountroot" "selftest" "" "" "" "" "$_mr_dir" 15 \
        >"$_mr_dir/monitor.out" 2>"$_mr_dir/monitor.err" || _mr_rc=$?
    cat "$_mr_dir/monitor.out"
    if [ -s "$_mr_dir/monitor.err" ]; then
        cat "$_mr_dir/monitor.err" >&2
    fi
    if [ "$_mr_rc" -eq 0 ] \
        && grep -q "APP_COTEDITOR_SWIFT_APPKIT_3_END_RC=0" "$_mr_dir/serial.clean.log" \
        && ! grep -q "reason=" "$_mr_dir/monitor.err"; then
        echo "CHECK selftest_recoverable_mountroot: PASS"
    else
        echo "CHECK selftest_recoverable_mountroot: FAIL rc=$_mr_rc"
        _fails=$((_fails + 1))
    fi

    echo "=== SELFTEST 2: terminal kernel panic -> kernel_panic ==="
    _pn_rc=0
    run_serial_monitor "selftest-panic" "selftest" "" "" "" "" "$_pn_dir" 15 \
        >"$_pn_dir/monitor.out" 2>"$_pn_dir/monitor.err" || _pn_rc=$?
    cat "$_pn_dir/monitor.out"
    if [ -s "$_pn_dir/monitor.err" ]; then
        cat "$_pn_dir/monitor.err" >&2
    fi
    if [ "$_pn_rc" -ne 0 ] && grep -q "reason=kernel_panic" "$_pn_dir/monitor.err"; then
        echo "CHECK selftest_kernel_panic: PASS"
    else
        echo "CHECK selftest_kernel_panic: FAIL rc=$_pn_rc"
        _fails=$((_fails + 1))
    fi

    echo "SELFTEST_FAILS=$_fails"
    if [ "$_fails" -ne 0 ]; then
        echo "HB-APP-COTEDITOR-SWIFT-APPKIT-3-SELFTEST-FAIL fails=$_fails"
        exit 1
    fi
    echo "HB-APP-COTEDITOR-SWIFT-APPKIT-3-SELFTEST-PASS fails=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
    if [ "$arg" = "--selftest-monitor" ]; then
        run_selftest_monitor
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-COTEDITOR-SWIFT-APPKIT-3"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-COTEDITOR-SWIFT-APPKIT-3" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/swift/app_coteditor_swift_appkit_specialkey_test.swift"
HOST_BIN="$GATE_OUT/host-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_ARCH=$(uname -m)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
mkdir -p "$GATE_OUT"

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS NSEvent.SpecialKey oracle (${HOST_ARCH}-apple-macos15.0)"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macos15.0" -sdk "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-COTEDITOR-SWIFT-APPKIT-3-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

find_qemu() {
    _bin="$1"
    if [ -n "${EDEN_QEMU_BIN:-}" ] && [ -x "$EDEN_QEMU_BIN" ]; then
        echo "$EDEN_QEMU_BIN"
        return 0
    fi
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
    _fw_override="${EDEN_EDK2_FD:-${LADDER_FW:-}}"
    if [ -n "$_fw_override" ] && [ -f "$_fw_override" ]; then
        echo "$_fw_override"
        return 0
    fi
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

    if [ "$_arch" != "arm64" ]; then
        gate_die "HB-APP-coteditor-swift-appkit-3-gate.sh supports arm64 HVF only (got $_arch)"
    fi

    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    run_serial_monitor "qemu" "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_outdir" "$_timeout"
}

check_specialkey_exports() {
    _arch="$1"
    _overlay="$2"
    _audit_json="$GATE_BUILD/app-corpus/audit-$_arch/coteditor.json"
    if [ ! -f "$_audit_json" ]; then
        gate_info "[$_arch] Skipping audit json cross-check (missing $_audit_json)"
        return 0
    fi
    /usr/bin/python3 - "$_overlay" "$_audit_json" <<'PY'
import json, subprocess, sys

overlay, audit_json = sys.argv[1:3]
out = subprocess.check_output(["nm", "-gU", overlay], text=True)
defined = set()
for line in out.splitlines():
    parts = line.split()
    if len(parts) >= 3 and parts[1] in ("T", "D", "S", "B", "R", "I"):
        defined.add(parts[2])

with open(audit_json) as f:
    d = json.load(f)
target = [
    s for s in d.get("missing_by_library", {}).get("AppKit", [])
    if "SpecialKey" in s or "specialKey" in s
]
missing = [s for s in target if s not in defined]
if missing:
    print(f"SPECIALKEY-EXPORT-FAIL missing={len(missing)}/{len(target)}: {missing[:10]}", file=sys.stderr)
    sys.exit(1)
print(f"SPECIALKEY-EXPORT-PASS {len(target)}/{len(target)} NSEvent.SpecialKey symbols exported in libswiftAppKit.dylib")
PY
}

ensure_fresh_swift_appkit_overlay() {
    _arch="$1"
    _outdir="$2"
    _overlay="$EDEN_SYSROOT/usr/lib/swift/libswiftAppKit.dylib"
    _src_dir="$GATE_ROOT/Libraries/SwiftOverlays/AppKit"
    _builder="$GATE_ROOT/tools/build-swift-appkit-overlay.sh"
    _need_rebuild=0

    if [ ! -f "$_overlay" ]; then
        _need_rebuild=1
    else
        for _src in "$_src_dir"/*.swift "$_src_dir"/*.c "$_builder"; do
            if [ -f "$_src" ] && [ "$_src" -nt "$_overlay" ]; then
                _need_rebuild=1
                break
            fi
        done
    fi

    [ "$_need_rebuild" -eq 1 ] || return 0

    gate_info "[$_arch] Rebuilding stale libswiftAppKit.dylib via tools/build-swift-appkit-overlay.sh"
    EDEN_SYSROOT="$EDEN_SYSROOT" EDEN_BUILD_DIR="$GATE_BUILD" \
        sh "$_builder" --arch "$_arch" > "$_outdir/swift-appkit-overlay-build.log" 2>&1 || {
            tail -n 40 "$_outdir/swift-appkit-overlay-build.log" >&2 || true
            gate_die "Failed to rebuild libswiftAppKit.dylib for $_arch"
        }
}

run_arch() {
    _arch="$1"
    if [ "$_arch" != "arm64" ]; then
        gate_die "HB-APP-coteditor-swift-appkit-3-gate.sh supports arm64 HVF only (got $_arch)"
    fi
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_obj="$_outdir/HB-APP-COTEDITOR-SWIFT-APPKIT-3-probe.o"
    _probe_bin="$_outdir/HB-APP-COTEDITOR-SWIFT-APPKIT-3-probe"
    _ak_overlay="$EDEN_SYSROOT/usr/lib/swift/libswiftAppKit.dylib"
    _ak_fw="$EDEN_SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"

    ensure_fresh_swift_appkit_overlay "$_arch" "$_outdir"

    gate_info "[$_arch] Verifying libswiftAppKit.dylib hygiene and zero @rpath linkage"
    gate_verify_bin "$_arch" "$_ak_overlay"
    if otool -L "$_ak_overlay" | grep -q '@rpath/'; then
        otool -L "$_ak_overlay" >&2
        gate_die "[$_arch] libswiftAppKit.dylib has forbidden @rpath linkage"
    fi
    check_specialkey_exports "$_arch" "$_ak_overlay"

    gate_info "[$_arch] Cross-compiling NSEvent.SpecialKey parity probe against EdenOS sysroot"
    xcrun swiftc -O -parse-as-library -target arm64-apple-macos15.0 -sdk "$HOST_SDK" \
        -c "$PROBE_SRC" -o "$_probe_obj"

    xcrun clang -arch arm64 -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        "$_probe_obj" \
        "$_ak_overlay" \
        "$_ak_fw" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCore.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCoreFoundation.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftCoreGraphics.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftObjectiveC.dylib" \
        "$EDEN_SYSROOT/usr/lib/swift/libswiftFoundation.dylib" \
        "$EDEN_SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
        "$EDEN_SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics" \
        "$EDEN_SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftDispatch \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftDarwin \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftIOKit \
        -Wl,-U,__swift_FORCE_LOAD_\$_swift_Builtin_float \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftCoreImage \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftMetal \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftOSLog \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftQuartzCore \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftUniformTypeIdentifiers \
        -Wl,-U,__swift_FORCE_LOAD_\$_swiftsimd \
        -lobjc -lSystem -o "$_probe_bin"

    for _dep in \
        libswiftCore.dylib \
        libswiftCoreFoundation.dylib \
        libswiftCoreGraphics.dylib \
        libswiftAppKit.dylib \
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
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-COTEDITOR-SWIFT-APPKIT-3-probe"
    cp -f "$SCRIPT_DIR/HB-APP-coteditor-swift-appkit-3-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-swift-appkit-3-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-COTEDITOR-SWIFT-APPKIT-3-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-coteditor-swift-appkit-3-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_arch] Booting QEMU and running NSEvent.SpecialKey parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-COTEDITOR-SWIFT-APPKIT-3-$_arch"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
