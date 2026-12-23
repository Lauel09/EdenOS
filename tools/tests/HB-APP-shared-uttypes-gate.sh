#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-uttypes-gate.sh -- APP-SHARED-UTTYPES-1
# Differential parity gate for CoreServices/LaunchServices UTType* APIs
# (firefox, transmission, vscodium, coteditor, sublime-text).
#
# Usage:
#   sh tools/tests/HB-APP-shared-uttypes-gate.sh [--arch arm64|amd64|both] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-shared-uttypes-probe}"
    OUT="/tmp/hb-app-shared-uttypes.out"
    ERR="/tmp/hb-app-shared-uttypes.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-SHARED-UTTYPES-FAIL reason=missing_probe path=$PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-shared-uttypes|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^APP-SHARED-UTTYPES-1-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-SHARED-UTTYPES-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SHARED-UTTYPES-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SHARED-UTTYPES-PASS fails=0 crashes=0"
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

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SHARED-UTTYPES-1"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SHARED-UTTYPES-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/launchservices/app_shared_uttypes_test.c"
LS_REGISTRY_SRC="$GATE_ROOT/Frameworks/CoreServices/LaunchServices/LSRegistry.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_NONLSD_OUT="$GATE_OUT/host.nonlsd.out"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
[ -f "$LS_REGISTRY_SRC" ] || gate_die "Missing compiled LaunchServices source: $LS_REGISTRY_SRC"

NON_LSD_KEYS="
conforms_self_html
equal_case_html
equal_neg_html_png
dyn_nonnull
dyn_prefix
dyn_is_dynamic
dyn_is_declared
dyn_conforms_self
dyn_equal_self
dyn_roundtrip_ext
dyn_data_is_dynamic
dyn_data_conforms_data
dyn_data_roundtrip_ext
dyn_ostype_is_dynamic
dyn_ostype_conforms_data
dyn_ostype_roundtrip
dyn_ostype_wrong_class_null
dyn_ostype_case_ne
dyn_pboard_is_dynamic
dyn_pboard_conforms_data
dyn_pboard_roundtrip
dyn_pboard_wrong_class_null
custom_cls_html_all_null
custom_cls_html_pref_null
custom_cls_dyn_is_dynamic
custom_cls_dyn_is_declared
custom_cls_dyn_roundtrip
custom_cls_dyn_pboard_null
custom_cls_dyn_ne_html
pct_is_dynamic
pct_is_declared
pct_roundtrip
pct_all_single_dyn
und_is_dynamic
und_is_declared
und_roundtrip
und_all_single_dyn
cross_mime_html_is_dynamic
cross_mime_html_ne_pub_html
cross_pub_html_ne_mime_html
cross_mime_html_not_conforms_html
cross_mime_html_roundtrip_mime
cross_mime_html_ext_null
null_equal
null_conforms
null_is_dynamic
null_is_declared
null_create_pref
null_copy_tag
null_copy_desc
"

cross_compile_probe() {
    _arch="$1"
    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-shared-uttypes-probe"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    gate_info "[$_arch] Cross-compiling stock-SDK UTType probe binary"
    # shellcheck disable=SC2086
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations $_cc_extra \
        -framework CoreServices -framework CoreFoundation \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"
}

# 1. Static check on compiled LaunchServices C implementation & probe
gate_info "Running static analysis on compiled LSRegistry.c and probe"
gate_verify_code "$LS_REGISTRY_SRC" "$PROBE_SRC"

# 2. Host macOS ground-truth oracle FIRST (never skipped)
HOST_LSD_BLOCKED=0
gate_info "Running host macOS UTType differential oracle"
xcrun clang -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" -framework CoreServices -framework CoreFoundation \
    "$PROBE_SRC" -o "$GATE_OUT/host-probe"
_host_rc=0
"$GATE_OUT/host-probe" >"$HOST_OUT" 2>"$GATE_OUT/host.err" || _host_rc=$?
cat "$HOST_OUT"

if ! grep -q "^APP-SHARED-UTTYPES-1-PROBE-DONE$" "$HOST_OUT"; then
    cat "$GATE_OUT/host.err" >&2
    gate_die "Host macOS oracle crashed or truncated before APP-SHARED-UTTYPES-1-PROBE-DONE (rc=$_host_rc)"
fi

if [ "$_host_rc" -eq 0 ] && grep -q "^FAILS=0$" "$HOST_OUT"; then
    gate_info "Host macOS oracle PASSED (FAILS=0)"
elif grep -q "^CHECK ext_html: dyn\." "$HOST_OUT"; then
    HOST_LSD_BLOCKED=1
    gate_info "Host Seatbelt sandbox blocked com.apple.lsd.mapdb; verifying every non-lsd host check"
    : >"$HOST_NONLSD_OUT"
    _verified_count=0
    for _k in $NON_LSD_KEYS; do
        if ! grep -q "^CHECK $_k:" "$HOST_OUT"; then
            cat "$GATE_OUT/host.err" >&2
            gate_die "Non-lsd host check missing CHECK line: $_k"
        fi
        if grep -q "^FAIL $_k:" "$GATE_OUT/host.err"; then
            cat "$GATE_OUT/host.err" >&2
            gate_die "Non-lsd host check failed: $_k"
        fi
        grep "^CHECK $_k:" "$HOST_OUT" >>"$HOST_NONLSD_OUT"
        _verified_count=$((_verified_count + 1))
    done
    [ "$_verified_count" -gt 0 ] || gate_die "No non-lsd host checks verified"
    gate_info "All $_verified_count non-lsd host macOS checks PASSED"
else
    cat "$GATE_OUT/host.err" >&2
    gate_die "Host macOS oracle failed (rc=$_host_rc)"
fi

if [ "$GATE_HOST_ONLY" = "1" ]; then
    for _a in $GATE_ARCHES; do
        gate_arch_vars "$_a"
        gate_verify_bin "$_a" "$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices"
        cross_compile_probe "$_a"
    done
    gate_info "Host-only pass complete (arches=$GATE_ARCHES)"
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
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "1",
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
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
        "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown",
        "-serial", "stdio",
    ]

guest_cmds = [
    "sh /usr/local/bin/HB-APP-shared-uttypes-gate.sh --guest",
    "echo APP_SHARED_UTTYPES_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_UTTYPES_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "APP-SHARED-UTTYPES-1-PROBE-DONE")):
        probe_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SHARED-UTTYPES-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SHARED-UTTYPES-PASS" not in clean or "APP_SHARED_UTTYPES_END_RC=0" not in clean:
    print(f"HB-APP-SHARED-UTTYPES-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SHARED-UTTYPES-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-shared-uttypes-probe"

    gate_info "[$_arch] Verifying CoreServices + LaunchServices binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices"

    cross_compile_probe "$_arch"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttypes-probe"
    cp -f "$SCRIPT_DIR/HB-APP-shared-uttypes-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttypes-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttypes-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttypes-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running LaunchServices UTType parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    if [ "$HOST_LSD_BLOCKED" = "0" ]; then
        gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SHARED-UTTYPES-1-$_arch"
    else
        gate_info "[$_arch] Host Seatbelt blocked lsd; diffing all host-verified non-lsd CHECK keys against guest"
        _eden_subset="$_outdir/eden.nonlsd.out"
        /usr/bin/python3 - "$HOST_NONLSD_OUT" "$_outdir/eden.out" "$_eden_subset" <<'PY'
import sys
host_path, eden_path, out_path = sys.argv[1:4]
host_keys = set()
with open(host_path) as f:
    for line in f:
        if line.startswith("CHECK ") and ":" in line:
            host_keys.add(line.split(":", 1)[0])
if not host_keys:
    sys.exit(1)
with open(eden_path) as fin, open(out_path, "w") as fout:
    for line in fin:
        if line.startswith("CHECK ") and ":" in line and line.split(":", 1)[0] in host_keys:
            fout.write(line)
PY
        gate_diff_compare "$HOST_NONLSD_OUT" "$_eden_subset" "APP-SHARED-UTTYPES-1-$_arch"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
