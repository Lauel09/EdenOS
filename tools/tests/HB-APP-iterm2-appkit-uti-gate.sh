#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-iterm2-appkit-uti-gate.sh
# Differential parity + static symbol/audit gate for APP-ITERM2-3-appkit-uti-overlay
# (libswiftAppKit.dylib + libswiftUniformTypeIdentifiers.dylib for iTerm2 3.7.10 & CotEditor 7.2.1).
#
# Usage:
#   sh tools/tests/HB-APP-iterm2-appkit-uti-gate.sh [--arch arm64|amd64|both] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-ITERM2-APPKIT-UTI-probe}"
    OUT="/tmp/hb-app-iterm2-appkit-uti.out"
    ERR="/tmp/hb-app-iterm2-appkit-uti.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-ITERM2-APPKIT-UTI-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    TMPDIR=/tmp "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-ITERM2-APPKIT-UTI|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-APP-ITERM2-APPKIT-UTI-PROBE-DONE$" "$OUT"; then
        echo "HB-APP-ITERM2-APPKIT-UTI-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-ITERM2-APPKIT-UTI-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-ITERM2-APPKIT-UTI-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-app-iterm2-appkit-uti"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-ITERM2-APPKIT-UTI" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/swift/app_iterm2_appkit_uti_overlay_test.swift"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_ARCH=$(uname -m)

[ -f "$PROBE_SRC" ] || gate_die "Missing parity probe source: $PROBE_SRC"

# 1. Host macOS ground-truth oracle (stock MacOSX.sdk)
gate_info "Compiling & running host macOS differential oracle (${HOST_ARCH}-apple-macosx12.0)"
HOST_BIN="$GATE_OUT/host-probe"
xcrun swiftc -O -parse-as-library -target "${HOST_ARCH}-apple-macosx12.0" -sdk "$HOST_SDK" \
    "$PROBE_SRC" -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^HB-APP-ITERM2-APPKIT-UTI-PROBE-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"
gate_info "Host macOS oracle PASS"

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

verify_overlay_exports() {
    _arch="$1"
    _ak_bin="$2"
    _uti_bin="$3"

    for _sym in \
        '_$s10Foundation9IndexPathV6AppKitE4item7sectionACSi_SitcfC' \
        '_$s10Foundation9IndexPathV6AppKitE4itemSivg' \
        '_$sSo17NSAnimationEffectV6AppKitE4show10centeredAt4size17completionHandlerySo7CGPointV_So6CGSizeVyyctF' \
        '_$sSo6CGRectV6AppKitE4clipyyF' \
        '_$sSo6CGRectV6AppKitE4fill5usingySo22NSCompositingOperationV_tF' \
        '_$sSo7NSEventC6AppKitE10SpecialKeyV7upArrowAEvgZ' \
        '_$sSo7NSEventC6AppKitE10SpecialKeyV9downArrowAEvgZ' \
        '_$sSo7NSEventC6AppKitE10SpecialKeyVMa' \
        '_$sSo7NSEventC6AppKitE10SpecialKeyVMn' \
        '_$sSo7NSEventC6AppKitE10SpecialKeyVSQACMc' \
        '_$sSo7NSEventC6AppKitE10specialKeyAbCE07SpecialE0VSgvg' \
        '_$sSo7NSSoundC6AppKitE4beepyyFZ'; do
        nm -gU "$_ak_bin" | grep -qF " ${_sym}" || gate_die "[$_arch] Missing exported symbol $_sym in $_ak_bin"
    done

    nm -gU "$_uti_bin" | grep -qF ' _$s10Foundation17URLResourceValuesV22UniformTypeIdentifiersE07contentE0AD6UTTypeVSgvg' || \
        gate_die "[$_arch] Missing URLResourceValues.contentType in $_uti_bin"

    gate_info "[$_arch] Verified all 12 libswiftAppKit + 1 libswiftUniformTypeIdentifiers exported symbols"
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
    "sh /usr/local/bin/HB-APP-iterm2-appkit-uti-gate.sh --guest",
    "echo APP_ITERM2_APPKIT_UTI_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_ITERM2_APPKIT_UTI_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "HB-APP-ITERM2-APPKIT-UTI-PROBE-DONE")):
        parity_lines.append(line)
with open(eden_out_path, "w") as f:
    f.write("\n".join(parity_lines) + "\n")

elapsed = time.monotonic() - start
for line in parity_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-ITERM2-APPKIT-UTI-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-ITERM2-APPKIT-UTI-PASS" not in clean or "APP_ITERM2_APPKIT_UTI_END_RC=0" not in clean:
    print(f"HB-APP-ITERM2-APPKIT-UTI-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-ITERM2-APPKIT-UTI-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_app_audit() {
    _arch="$1"
    _audit_dir="$GATE_BUILD/app-corpus/audit-$_arch"
    _scoreboard="$GATE_ROOT/tools/tests/desktop-e2e/app_scoreboard.py"
    if [ ! -f "$_scoreboard" ] || [ ! -d "$_audit_dir" ]; then
        gate_info "[$_arch] Skipping static app audit (scoreboard or audit dir unavailable)"
        return 0
    fi
    gate_info "[$_arch] Running iterm2 + coteditor static audit"
    for _app in iterm2 coteditor; do
        /usr/bin/python3 "$_scoreboard" audit --app "$_app" --arch "$_arch" || true
    done
    /usr/bin/python3 - "$_audit_dir" <<'PY'
import json, os, sys

audit_dir = sys.argv[1]
with open(os.path.join(audit_dir, "iterm2.json")) as f:
    it = json.load(f).get("missing_by_library", {})
with open(os.path.join(audit_dir, "coteditor.json")) as f:
    ce = json.load(f).get("missing_by_library", {})

it_ak = it.get("libswiftAppKit", [])
it_uti = it.get("libswiftUniformTypeIdentifiers", [])
ce_uti = ce.get("libswiftUniformTypeIdentifiers", [])

if it_ak or it_uti or ce_uti:
    print(f"AUDIT-FAIL iterm2_ak={it_ak} iterm2_uti={it_uti} coteditor_uti={ce_uti}", file=sys.stderr)
    sys.exit(1)

print("AUDIT-PASS iterm2=(0 libswiftAppKit, 0 libswiftUniformTypeIdentifiers) coteditor=(0 libswiftUniformTypeIdentifiers)")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_bin="$_outdir/HB-APP-ITERM2-APPKIT-UTI-probe"
    _ak_bin="$EDEN_SYSROOT/usr/lib/swift/libswiftAppKit.dylib"
    _uti_bin="$EDEN_SYSROOT/usr/lib/swift/libswiftUniformTypeIdentifiers.dylib"

    gate_info "[$_arch] Verifying libswiftAppKit + libswiftUniformTypeIdentifiers binary hygiene & exports"
    gate_verify_bin "$_arch" "$_ak_bin"
    gate_verify_bin "$_arch" "$_uti_bin"
    verify_overlay_exports "$_arch" "$_ak_bin" "$_uti_bin"

    gate_info "[$_arch] Cross-compiling stock-SDK AppKit/UTI overlay probe"
    _swift_target="arm64-apple-macosx12.0"
    _swift_extra=""
    if [ "$_arch" = "amd64" ]; then
        _swift_target="x86_64-apple-macosx14.0"
        _swift_extra="-Xcc -mno-avx -Xcc -mno-avx2"
    fi
    xcrun swiftc -O -parse-as-library -target "$_swift_target" -sdk "$HOST_SDK" $_swift_extra \
        "$PROBE_SRC" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-ITERM2-APPKIT-UTI-probe"
    cp -f "$SCRIPT_DIR/HB-APP-iterm2-appkit-uti-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-iterm2-appkit-uti-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-ITERM2-APPKIT-UTI-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-iterm2-appkit-uti-gate.sh"

    _mkarch="$_arch"
    [ "$_arch" = "amd64" ] && _mkarch="x86_64"
    _timeout=240
    [ "$_arch" = "amd64" ] && _timeout=420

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

    gate_info "[$_arch] Booting QEMU and running AppKit/UTI overlay parity probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" "$_timeout"
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-ITERM2-APPKIT-UTI-$_arch"
    check_app_audit "$_arch"

    if [ "${KEEP_IMAGES:-0}" != "1" ]; then
        rm -f "$_outdir/gate.img" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img"
    fi
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
