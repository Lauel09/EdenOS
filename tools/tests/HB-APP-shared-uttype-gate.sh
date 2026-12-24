#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-uttype-gate.sh
# Differential parity gate for APP-SHARED-UTTYPE-1:
#   1. UniformTypeIdentifiers.framework (UTType, dynamic UTIs, exported/imported
#      types, conformance, NSSecureCoding, NSString/NSURL UTAdditions)
#   2. CoreServices/LaunchServices UTType* C API parity
# Shared by coteditor, transmission, iterm2, vscodium, firefox, sublime-text, vlc.
#
# Usage:
#   sh tools/tests/HB-APP-shared-uttype-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    LS_PROBE="${LS_PROBE:-/usr/local/bin/HB-APP-shared-uttype-probe}"
    OBJC_PROBE="${OBJC_PROBE:-/usr/local/bin/HB-APP-shared-uttype-objc-probe}"
    LS_OUT="/tmp/hb-app-shared-uttype-ls.out"
    LS_ERR="/tmp/hb-app-shared-uttype-ls.err"
    OBJC_OUT="/tmp/hb-app-shared-uttype-objc.out"
    OBJC_ERR="/tmp/hb-app-shared-uttype-objc.err"

    if [ ! -x "$OBJC_PROBE" ]; then
        echo "HB-APP-SHARED-UTTYPE-FAIL reason=missing_objc_probe path=$OBJC_PROBE"
        exit 1
    fi

    OBJC_RC=0
    "$OBJC_PROBE" >"$OBJC_OUT" 2>"$OBJC_ERR" || OBJC_RC=$?
    cat "$OBJC_OUT"
    if [ -s "$OBJC_ERR" ]; then
        echo "--- OBJC PROBE STDERR ---"
        cat "$OBJC_ERR"
    fi

    LS_RC=0
    if [ -x "$LS_PROBE" ]; then
        "$LS_PROBE" >"$LS_OUT" 2>"$LS_ERR" || LS_RC=$?
        if [ -s "$LS_ERR" ]; then
            echo "--- LS PROBE STDERR ---"
            cat "$LS_ERR"
        fi
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-shared-uttype|\.crash$|\.ips$' || true)
    fi

    if [ "$OBJC_RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OBJC_OUT" || ! grep -q "^HB-APP-SHARED-UTTYPE-OBJC-PROBE-DONE$" "$OBJC_OUT"; then
        echo "HB-APP-SHARED-UTTYPE-FAIL reason=objc_probe_failed rc=$OBJC_RC crashes=$CRASHES"
        exit 1
    fi
    if [ -x "$LS_PROBE" ]; then
        if [ "$LS_RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$LS_OUT" || ! grep -q "^HB-APP-SHARED-UTTYPE-PROBE-DONE$" "$LS_OUT"; then
            echo "HB-APP-SHARED-UTTYPE-FAIL reason=ls_probe_failed rc=$LS_RC crashes=$CRASHES"
            exit 1
        fi
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SHARED-UTTYPE-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SHARED-UTTYPE-PASS fails=0 crashes=0"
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

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SHARED-UTTYPE-1"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SHARED-UTTYPE-1" "$@"

OBJC_PROBE_SRC="$GATE_ROOT/tools/tests/apitests/uniformtypeidentifiers/app_shared_uttype_test.m"
LS_PROBE_SRC="$GATE_ROOT/tools/tests/apitests/coreservices/app_shared_uttype_test.c"
HOST_OUT="$GATE_OUT/host.out"
HOST_ERR="$GATE_OUT/host.err"
HOST_DIFF_OUT="$HOST_OUT"
HOST_SDK=$(xcrun --show-sdk-path)

[ -f "$OBJC_PROBE_SRC" ] || gate_die "Missing ObjC probe source: $OBJC_PROBE_SRC"

# 1. Host macOS ground-truth oracle for UniformTypeIdentifiers (must compile cleanly)
gate_info "Compiling & running host macOS UniformTypeIdentifiers differential oracle"
HOST_BIN="$GATE_OUT/app_shared_uttype_host"
xcrun clang -fobjc-arc -O2 -Wall -Wextra -Werror \
    -isysroot "$HOST_SDK" -framework Foundation -framework UniformTypeIdentifiers \
    "$OBJC_PROBE_SRC" -o "$HOST_BIN"

HOST_LSD_BLOCKED=0
HOST_RC=0
"$HOST_BIN" >"$HOST_OUT" 2>"$HOST_ERR" || HOST_RC=$?
grep -q "^HB-APP-SHARED-UTTYPE-OBJC-PROBE-DONE$" "$HOST_OUT" || {
    cat "$HOST_ERR" >&2
    gate_die "Host oracle missing DONE marker (rc=$HOST_RC)"
}

if [ "$HOST_RC" -eq 0 ] && grep -q "^FAILS=0$" "$HOST_OUT"; then
    _host_checks=$(grep -c '^CHECK ' "$HOST_OUT" || true)
    gate_info "Host macOS oracle PASS: $_host_checks/$_host_checks CHECKs (FAILS=0)"
elif grep -q "^CHECK ext_txt: dyn\." "$HOST_OUT"; then
    # Seatbelt sandbox blocked Mach IPC to com.apple.lsd.mapdb.
    # Verify every non-lsd check on host macOS (0 failures allowed) and diff those
    # keys against EdenOS, while still enforcing 100% (FAILS=0) on EdenOS.
    HOST_LSD_BLOCKED=1
    HOST_DIFF_OUT="$GATE_OUT/host-nonlsd.out"
    gate_info "Host Seatbelt sandbox blocked com.apple.lsd.mapdb; verifying all non-lsd host CHECKs"
    /usr/bin/python3 - "$HOST_OUT" "$HOST_ERR" "$HOST_DIFF_OUT" <<'PY'
import sys

host_out, host_err, out_path = sys.argv[1:4]
lsd_keys = {
    "dyn1_rt_conf_item",
    "exp2_conf_plain", "exp2_conf_text", "exp2_conf_data",
    "exp2_sups_has_plain", "exp2_sups_has_text",
    "exp2_is_sub_plain", "plain_is_sup_exp2",
    "imp2_conf_json", "imp2_conf_text",
    "plain_conf_text", "plain_conf_data", "plain_conf_item",
    "plain_is_sub_text", "text_is_sup_plain",
    "png_sups_has_image", "png_sups_has_data",
    "loc_desc_plain_nonempty", "loc_desc_png_nonempty",
    "url_appComp_app_isDir", "url_appComp_rtfd_isDir",
    "ext_txt", "ext_PNG", "mime_png", "mime_UPPER",
}
with open(host_err) as ef:
    for line in ef:
        line = line.strip()
        if line.startswith("FAIL "):
            key = line.split()[1].rstrip(":")
            if key not in lsd_keys:
                print(f"Unexpected non-lsd host failure: {line}", file=sys.stderr)
                sys.exit(1)
kept = 0
with open(host_out) as inp, open(out_path, "w") as out:
    for line in inp:
        if line.startswith("CHECK "):
            key = line.split()[1].rstrip(":")
            if key in lsd_keys:
                continue
            kept += 1
            out.write(line)
print(f"Host non-lsd oracle PASS: {kept}/{kept} CHECKs verified (0 failures)")
PY
else
    cat "$HOST_OUT" >&2
    cat "$HOST_ERR" >&2
    gate_die "Host macOS oracle failed unexpectedly (rc=$HOST_RC)"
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
    "sh /usr/local/bin/HB-APP-shared-uttype-gate.sh --guest",
    "echo APP_SHARED_UTTYPE_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_UTTYPE_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-SHARED-UTTYPE-OBJC-PROBE-DONE")):
        probe_lines.append(line)
        if line == "HB-APP-SHARED-UTTYPE-OBJC-PROBE-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SHARED-UTTYPE-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SHARED-UTTYPE-PASS" not in clean or "APP_SHARED_UTTYPE_END_RC=0" not in clean:
    for line in clean.splitlines():
        if line.startswith(("FAIL ", "HB-APP-SHARED-UTTYPE-FAIL", "--- ")):
            print(f"  [{arch}] {line}", file=sys.stderr)
    print(f"HB-APP-SHARED-UTTYPE-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SHARED-UTTYPE-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _objc_bin="$_outdir/HB-APP-shared-uttype-objc-probe"
    _ls_bin="$_outdir/HB-APP-shared-uttype-probe"

    gate_info "[$_arch] Verifying UniformTypeIdentifiers + CoreServices binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/CoreServices"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices"

    gate_info "[$_arch] Cross-compiling stock-SDK UniformTypeIdentifiers probe binary"
    _slice_arch="arm64"
    _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"
        _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    # shellcheck disable=SC2086
    xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
        -fobjc-arc -O2 -Wall -Wextra -Werror $_cc_extra \
        -framework Foundation -framework UniformTypeIdentifiers \
        "$OBJC_PROBE_SRC" -o "$_objc_bin"
    gate_verify_bin "$_arch" "$_objc_bin"

    if [ -f "$LS_PROBE_SRC" ]; then
        # shellcheck disable=SC2086
        xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
            -O2 -Wall -Wextra -Werror $_cc_extra \
            -framework CoreServices -framework CoreFoundation \
            "$LS_PROBE_SRC" -o "$_ls_bin"
        gate_verify_bin "$_arch" "$_ls_bin"
    fi

    gate_info "[$_arch] Staging probes & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_objc_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttype-objc-probe"
    chmod +x "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttype-objc-probe"
    if [ -f "$_ls_bin" ]; then
        cp -f "$_ls_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttype-probe"
        chmod +x "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttype-probe"
    fi
    cp -f "$SCRIPT_DIR/HB-APP-shared-uttype-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttype-gate.sh"
    chmod +x "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-uttype-gate.sh"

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

    gate_info "[$_arch] Booting QEMU and running UniformTypeIdentifiers + LaunchServices parity probes"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    if [ "$HOST_LSD_BLOCKED" = "0" ]; then
        gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SHARED-UTTYPE-1-$_arch"
    else
        gate_info "[$_arch] Diffing all host-verified non-lsd CHECK keys against guest"
        _eden_subset="$_outdir/eden-nonlsd.out"
        /usr/bin/python3 - "$HOST_DIFF_OUT" "$_outdir/eden.out" "$_eden_subset" <<'PY'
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
        gate_diff_compare "$HOST_DIFF_OUT" "$_eden_subset" "APP-SHARED-UTTYPE-1-$_arch"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
