#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-firefox-5-rlimit-nofile-gate.sh -- APP-FIREFOX-5
# Differential parity gate for PID 1 launchd kern.maxfiles / kern.maxfilesperproc
# and setrlimit(RLIMIT_NOFILE, ...) above OPEN_MAX (10240).
#
# Usage:
#   sh tools/tests/HB-APP-firefox-5-rlimit-nofile-gate.sh [--arch arm64|amd64|both] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-firefox-5-rlimit-nofile-probe}"
    OUT="/tmp/hb-app-firefox-5-rlimit-nofile.out"
    ERR="/tmp/hb-app-firefox-5-rlimit-nofile.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-FIREFOX-5-FAIL reason=missing_probe path=$PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-firefox-5|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^APP-FIREFOX-5-RLIMIT-NOFILE-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-FIREFOX-5-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-FIREFOX-5-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-FIREFOX-5-PASS fails=0 crashes=0"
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

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-FIREFOX-5"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-FIREFOX-5-rlimit-nofile" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/launchd/app_firefox_rlimit_nofile_test.c"
HOST_OUT="$GATE_OUT/host.out"

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"

cross_compile_probe() {
    _arch="$1"
    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-firefox-5-rlimit-nofile-probe"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    gate_info "[$_arch] Cross-compiling RLIMIT_NOFILE probe"
    # shellcheck disable=SC2086
    env -u MACOSX_DEPLOYMENT_TARGET \
        "$GATE_TC/usr/bin/clang" --target="$EDEN_TRIPLE" $_cc_extra \
        --sysroot="$EDEN_SDK" -isysroot "$EDEN_SDK" -mmacosx-version-min=10.15 \
        -std=c11 -O2 -Wall -Wextra -Werror -Wno-incompatible-sysroot \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" \
        --ld-path="$GATE_TC/usr/bin/ld64.lld" \
        "$PROBE_SRC" -lSystem -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"
}

ensure_fresh_launchd() {
    _arch="$1"
    _launchd_bin="$EDEN_SYSROOT/sbin/launchd"
    _launchd_src="$GATE_ROOT/BSD/sbin/launchd"
    _need_rebuild=0

    if [ ! -x "$_launchd_bin" ]; then
        _need_rebuild=1
    else
        for _src in "$_launchd_src"/*.c "$_launchd_src"/*.h "$_launchd_src/Makefile"; do
            if [ -f "$_src" ] && [ "$_src" -nt "$_launchd_bin" ]; then
                _need_rebuild=1
                break
            fi
        done
    fi

    [ "$_need_rebuild" -eq 1 ] || return 0

    _bmake=$(command -v bmake 2>/dev/null || true)
    if [ -z "$_bmake" ] && command -v brew >/dev/null 2>&1; then
        _bp=$(brew --prefix 2>/dev/null || true)
        [ -n "$_bp" ] && [ -x "$_bp/bin/bmake" ] && _bmake="$_bp/bin/bmake"
    fi
    [ -n "$_bmake" ] || gate_die "bmake not found; cannot rebuild stale $_launchd_bin"

    _objdir="$GATE_BUILD/out/${_arch}-launchd-obj"
    _wrap="$_objdir/cc-${_arch}"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    gate_info "[$_arch] Rebuilding stale /sbin/launchd from BSD/sbin/launchd"
    gate_acquire_lock
    mkdir -p "$_objdir"
    cat > "$_wrap" <<EOF
#!/bin/sh
unset MACOSX_DEPLOYMENT_TARGET
exec "$GATE_TC/usr/bin/clang" --target="$EDEN_TRIPLE" $_cc_extra "\$@"
EOF
    chmod +x "$_wrap"

    env -u MACOSX_DEPLOYMENT_TARGET \
        PATH="$GATE_TC/usr/bin:$PATH" \
        MAKESYSPATH="$GATE_ROOT/BSD/share/mk" \
        MAKEOBJDIRPREFIX="$_objdir" \
        CC="$_wrap" \
        "$_bmake" -C "$_launchd_src" \
            "TARGET_ARCH=$_arch" \
            "ROOT_BINARY_DIR=$GATE_BUILD" \
            "SYSROOT_DIR=$EDEN_SYSROOT" \
            "EDEN_SDKROOT=$EDEN_SDK" \
            "TOOLS=$GATE_TC/usr/bin" \
            "MACOS_VERSION_MIN=10.15" \
            all > "$GATE_OUT/$_arch/launchd-build.log" 2>&1 || {
                gate_release_lock
                tail -n 40 "$GATE_OUT/$_arch/launchd-build.log" >&2 || true
                gate_die "Failed to rebuild /sbin/launchd for $_arch"
            }
    gate_release_lock
}

# 1. Host macOS ground-truth oracle FIRST
gate_info "Running host macOS RLIMIT_NOFILE differential oracle"
gate_diff_host "$PROBE_SRC" "$HOST_OUT" -- -O2 -Wall -Wextra -Werror
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APP-FIREFOX-5-RLIMIT-NOFILE-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    for _a in $GATE_ARCHES; do
        gate_arch_vars "$_a"
        mkdir -p "$GATE_OUT/$_a"
        ensure_fresh_launchd "$_a"
        gate_verify_bin "$_a" "$EDEN_SYSROOT/sbin/launchd"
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

    python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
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
    "sh /usr/local/bin/HB-APP-firefox-5-rlimit-nofile-gate.sh --guest",
    "echo APP_FIREFOX_5_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_FIREFOX_5_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "INFO ", "FAIL ", "FAILS=", "APP-FIREFOX-5-RLIMIT-NOFILE-PROBE-DONE", "HB-APP-FIREFOX-5-")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-FIREFOX-5-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-FIREFOX-5-PASS" not in clean or "APP_FIREFOX_5_END_RC=0" not in clean:
    print(f"HB-APP-FIREFOX-5-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(2)

print(f"HB-APP-FIREFOX-5-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-firefox-5-rlimit-nofile-probe"

    ensure_fresh_launchd "$_arch"

    gate_info "[$_arch] Verifying /sbin/launchd binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/sbin/launchd"

    cross_compile_probe "$_arch"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-5-rlimit-nofile-probe"
    cp -f "$SCRIPT_DIR/HB-APP-firefox-5-rlimit-nofile-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-5-rlimit-nofile-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-5-rlimit-nofile-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-firefox-5-rlimit-nofile-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running RLIMIT_NOFILE parity probe"
    _qemu_rc=0
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout" || _qemu_rc=$?
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-FIREFOX-5-$_arch"
    [ "$_qemu_rc" -eq 0 ] || gate_die "Guest probe exited with rc=$_qemu_rc"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
