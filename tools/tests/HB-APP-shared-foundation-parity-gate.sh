#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-APP-shared-foundation-parity-gate.sh
# Differential & dual-arch symbol/link parity gate for APP-SHARED-FOUNDATION-1:
#   (1) Host macOS ground-truth compile & run of app_shared_foundation_parity_test.m
#   (2) nm -gU exported-symbol parity across host Foundation.tbd, sysroot-arm64
#       Foundation, and sysroot-amd64 Foundation (mandatory ___NSPushExceptionFrame /
#       ___NSPopExceptionFrame, core OBJC_CLASS_* set, arm64 vs amd64 parity, and
#       no self-referential LC_LOAD_DYLIB)
#   (3) x86_64 cross-compile + link of app_shared_foundation_parity_test.m against
#       sysroot-amd64 Foundation (compile/link + verify-bin only; never boots amd64 VM)
#   (4) arm64 cross-compile + link + verify-bin + arm64 HVF runtime parity (when
#       not --host-only)
#
# Usage:
#   sh tools/tests/HB-APP-shared-foundation-parity-gate.sh [--arch arm64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-APP-SHARED-FOUNDATION-PARITY-probe}"
    OUT="/tmp/hb-app-shared-foundation-parity.out"
    ERR="/tmp/hb-app-shared-foundation-parity.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-APP-SHARED-FOUNDATION-PARITY-FAIL reason=missing_probe path=$PROBE"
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
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'HB-APP-SHARED-FOUNDATION-PARITY|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^APP-SHARED-FOUNDATION-PARITY-DONE$" "$OUT"; then
        echo "HB-APP-SHARED-FOUNDATION-PARITY-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-APP-SHARED-FOUNDATION-PARITY-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-APP-SHARED-FOUNDATION-PARITY-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-APP-SHARED-FOUNDATION-1"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "APP-SHARED-FOUNDATION-1" "$@"

PROBE_SRC="$GATE_ROOT/tools/tests/apitests/foundation/app_shared_foundation_parity_test.m"
HOST_BIN="$GATE_OUT/host-probe"
HOST_OUT="$GATE_OUT/host.out"
HOST_SDK=$(xcrun --show-sdk-path)
HOST_TBD="$HOST_SDK/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation.tbd"
ARM64_FDN="$GATE_BUILD/sysroot-arm64/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
AMD64_FDN="$GATE_BUILD/sysroot-amd64/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"

[ -f "$PROBE_SRC" ] || gate_die "Missing probe source: $PROBE_SRC"
mkdir -p "$GATE_OUT"

TOTAL_FAILS=0

# 1. Host macOS ground-truth oracle
gate_info "Running host macOS Foundation parity oracle"
xcrun clang -O2 -Wall -Wno-deprecated-declarations -isysroot "$HOST_SDK" \
    "$PROBE_SRC" -framework Foundation -o "$HOST_BIN"
"$HOST_BIN" > "$HOST_OUT"
cat "$HOST_OUT"
grep -q "^FAILS=0$" "$HOST_OUT" || gate_die "Host oracle reported non-zero FAILS"
grep -q "^APP-SHARED-FOUNDATION-PARITY-DONE$" "$HOST_OUT" || gate_die "Host oracle missing DONE marker"

# 2. Exported-symbol parity check (host TBD vs sysroot-arm64 vs sysroot-amd64)
gate_info "Checking Foundation exported-symbol parity (host vs sysroot-arm64 vs sysroot-amd64)"
[ -f "$ARM64_FDN" ] || gate_die "Missing sysroot-arm64 Foundation: $ARM64_FDN"
[ -f "$AMD64_FDN" ] || gate_die "Missing sysroot-amd64 Foundation: $AMD64_FDN"

SYM_RC=0
/usr/bin/python3 - "$HOST_TBD" "$ARM64_FDN" "$AMD64_FDN" <<'PY' || SYM_RC=$?
import subprocess
import sys

host_tbd, arm64_fdn, amd64_fdn = sys.argv[1:4]

def defined_globals(path):
    out = subprocess.check_output(["nm", "-gU", path], text=True)
    syms = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[1] in ("T", "D", "S", "B", "R", "I", "C"):
            syms.add(parts[2])
    return syms

def has_self_dep(path):
    out = subprocess.check_output(["otool", "-L", path], text=True)
    lines = [l.strip() for l in out.splitlines()[1:] if l.strip()]
    for line in lines[1:]:
        if "/Foundation.framework/Versions/C/Foundation " in line:
            return True
    return False

def is_abi_noise(sym):
    # Genuine arch/ABI-only symbols that legitimately differ between arm64 and x86_64
    if sym.startswith(("___aarch64_", "___arm64_", "___x86_64_")):
        return True
    if "Darwin_arm64" in sym or "Darwin_x86_64" in sym:
        return True
    if sym.endswith(("_stret", "_fpret", "_fp2ret")):
        return True
    return False

arm64_syms = defined_globals(arm64_fdn)
amd64_syms = defined_globals(amd64_fdn)

arm64_classes = {s for s in arm64_syms if s.startswith("_OBJC_CLASS_$_")}
amd64_classes = {s for s in amd64_syms if s.startswith("_OBJC_CLASS_$_")}

required_syms = [
    "___NSPushExceptionFrame",
    "___NSPopExceptionFrame",
    "_NSGenericException",
    "_NSRangeException",
    "_OBJC_CLASS_$_NSString",
    "_OBJC_CLASS_$_NSException",
    "_OBJC_CLASS_$_NSArray",
    "_OBJC_CLASS_$_NSDictionary",
    "_OBJC_CLASS_$_NSData",
    "_OBJC_CLASS_$_NSURL",
    "_OBJC_CLASS_$_NSThread",
    "_OBJC_CLASS_$_NSRunLoop",
    "_OBJC_CLASS_$_NSBundle",
    "_OBJC_CLASS_$_NSFileManager",
    "_OBJC_CLASS_$_NSProcessInfo",
]

host_tbd_text = ""
try:
    with open(host_tbd, "r", encoding="utf-8", errors="ignore") as f:
        host_tbd_text = f.read()
except OSError:
    pass

host_core_classes = [
    "NSObject", "NSString", "NSException", "NSArray", "NSDictionary",
    "NSData", "NSURL", "NSThread", "NSRunLoop", "NSBundle", "NSFileManager", "NSProcessInfo",
]
host_present = sum(1 for c in host_core_classes if c in host_tbd_text)

fails = 0
print(f"PARITY_METRICS host_core_classes={host_present}/{len(host_core_classes)} "
      f"arm64_globals={len(arm64_syms)} amd64_globals={len(amd64_syms)} "
      f"arm64_objc_classes={len(arm64_classes)} amd64_objc_classes={len(amd64_classes)}")

for label, syms in (("arm64", arm64_syms), ("amd64", amd64_syms)):
    missing = [s for s in required_syms if s not in syms]
    if missing:
        print(f"CHECK {label}_required_symbols FAIL missing={len(missing)} sample={missing[:6]}")
        fails += 1
    else:
        print(f"CHECK {label}_required_symbols PASS ({len(required_syms)}/{len(required_syms)})")

missing_in_amd64 = sorted(s for s in (arm64_syms - amd64_syms) if not is_abi_noise(s))
missing_in_arm64 = sorted(s for s in (amd64_syms - arm64_syms) if not is_abi_noise(s))
missing_classes_amd64 = sorted(arm64_classes - amd64_classes)
missing_classes_arm64 = sorted(amd64_classes - arm64_classes)

if missing_classes_amd64 or missing_classes_arm64:
    print(f"CHECK objc_class_parity FAIL arm64_only={len(missing_classes_amd64)} "
          f"amd64_only={len(missing_classes_arm64)} sample={missing_classes_amd64[:6]}")
    fails += 1
else:
    print(f"CHECK objc_class_parity PASS ({len(arm64_classes)} classes match)")

if missing_in_amd64 or missing_in_arm64:
    print(f"CHECK exported_symbol_parity FAIL arm64_only={len(missing_in_amd64)} "
          f"amd64_only={len(missing_in_arm64)} "
          f"arm64_only_sample={missing_in_amd64[:8]} amd64_only_sample={missing_in_arm64[:8]}")
    fails += 1
else:
    print(f"CHECK exported_symbol_parity PASS (arm64={len(arm64_syms)} amd64={len(amd64_syms)})")

for label, path in (("arm64", arm64_fdn), ("amd64", amd64_fdn)):
    if has_self_dep(path):
        print(f"CHECK {label}_no_self_link FAIL ({path} links against itself)")
        fails += 1
    else:
        print(f"CHECK {label}_no_self_link PASS")

print(f"SYMBOL_PARITY_FAILS={fails}")
sys.exit(0 if fails == 0 else 1)
PY
if [ "$SYM_RC" -ne 0 ]; then
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
fi

# 3. x86_64 cross-compile + link against sysroot-amd64 Foundation (never boot amd64 VM)
gate_info "Linking x86_64 apitest referencing ___NSPushExceptionFrame against sysroot-amd64 Foundation"
gate_arch_vars "amd64"
AMD64_OUT="$GATE_OUT/amd64"
mkdir -p "$AMD64_OUT"
AMD64_OBJ="$AMD64_OUT/HB-APP-SHARED-FOUNDATION-PARITY-probe-x86_64.o"
AMD64_BIN="$AMD64_OUT/HB-APP-SHARED-FOUNDATION-PARITY-probe-x86_64"
AMD64_LINK_LOG="$AMD64_OUT/link.log"

LINK_RC=0
(
    xcrun clang -arch x86_64 -march=penryn -mno-avx -mno-avx2 -mno-fma \
        -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wno-deprecated-declarations -DEDEN_TEST_EXCEPTION_FRAMES=1 \
        -c "$PROBE_SRC" -o "$AMD64_OBJ" && \
    "$GATE_TC/usr/bin/clang" -target x86_64-apple-darwin -arch x86_64 \
        -mmacosx-version-min=10.15 -isysroot "$EDEN_SYSROOT" \
        "$AMD64_OBJ" "$AMD64_FDN" \
        "$EDEN_SYSROOT/usr/lib/libobjc.A.dylib" \
        "$EDEN_SYSROOT/usr/lib/libSystem.B.dylib" \
        -o "$AMD64_BIN"
) >"$AMD64_LINK_LOG" 2>&1 || LINK_RC=$?
if [ "$LINK_RC" -ne 0 ]; then
    echo "CHECK amd64_x86_64_link FAIL rc=$LINK_RC"
    cat "$AMD64_LINK_LOG"
    TOTAL_FAILS=$((TOTAL_FAILS + 1))
else
    echo "CHECK amd64_x86_64_link PASS"
    if ! sh "$GATE_ROOT/tools/fleet/verify-bin.sh" amd64 "$AMD64_BIN"; then
        echo "CHECK amd64_probe_verify_bin FAIL"
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    else
        echo "CHECK amd64_probe_verify_bin PASS"
    fi
fi

# Verify both Foundation dylibs via verify-bin.sh (0 leaks, 0 AVX)
for _varch in arm64 amd64; do
    _vfdn="$GATE_BUILD/sysroot-${_varch}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    if ! sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_varch" "$_vfdn"; then
        echo "CHECK ${_varch}_foundation_verify_bin FAIL"
        TOTAL_FAILS=$((TOTAL_FAILS + 1))
    else
        echo "CHECK ${_varch}_foundation_verify_bin PASS"
    fi
done

if [ "$TOTAL_FAILS" -ne 0 ]; then
    echo "FAILS=$TOTAL_FAILS"
    gate_die "Foundation parity/link checks failed (FAILS=$TOTAL_FAILS)"
fi

if [ "$GATE_HOST_ONLY" = "1" ]; then
    echo "FAILS=0"
    gate_info "Host + dual-arch symbol/link parity pass complete"
    exit 0
fi

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix="${HOMEBREW_PREFIX:-}"
    if [ -z "$_brew_prefix" ] && command -v brew >/dev/null 2>&1; then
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
    _brew_prefix="${HOMEBREW_PREFIX:-}"
    if [ -z "$_brew_prefix" ] && command -v brew >/dev/null 2>&1; then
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

    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_eden_out" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, eden_out_path, timeout_s = sys.argv[1:11]
timeout = float(timeout_s)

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

guest_cmds = [
    "sh /usr/local/bin/HB-APP-shared-foundation-parity-gate.sh --guest",
    "echo APP_SHARED_FOUNDATION_PARITY_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"APP_SHARED_FOUNDATION_PARITY_END_RC=(\d+)")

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
    if line.startswith(("CHECK ", "CHECKS=", "FAILS=", "APP-SHARED-FOUNDATION-PARITY-DONE")):
        probe_lines.append(line)
        if line == "APP-SHARED-FOUNDATION-PARITY-DONE":
            break
with open(eden_out_path, "w") as f:
    f.write("\n".join(probe_lines) + "\n")

elapsed = time.monotonic() - start
for line in probe_lines:
    print(f"  [{arch}] {line}")

if not done:
    print(f"HB-APP-SHARED-FOUNDATION-PARITY-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-APP-SHARED-FOUNDATION-PARITY-PASS" not in clean or "APP_SHARED_FOUNDATION_PARITY_END_RC=0" not in clean:
    print(f"HB-APP-SHARED-FOUNDATION-PARITY-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-APP-SHARED-FOUNDATION-PARITY-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

# 4. arm64 link + verify-bin + arm64 HVF runtime parity (never boot amd64 VM)
for _a in $GATE_ARCHES; do
    if [ "$_a" != "arm64" ]; then
        gate_info "[$_a] Skipping VM boot (amd64 is compile/link + verify-bin only)"
        continue
    fi
    gate_arch_vars "$_a"
    _outdir="$GATE_OUT/$_a"
    mkdir -p "$_outdir"
    _probe_obj="$_outdir/HB-APP-SHARED-FOUNDATION-PARITY-probe.o"
    _probe_bin="$_outdir/HB-APP-SHARED-FOUNDATION-PARITY-probe"

    gate_info "[$_a] Cross-compiling Foundation parity probe against sysroot-arm64"
    xcrun clang -arch arm64 -mmacosx-version-min=10.15 -isysroot "$HOST_SDK" \
        -O2 -Wall -Wno-deprecated-declarations -DEDEN_TEST_EXCEPTION_FRAMES=1 \
        -c "$PROBE_SRC" -o "$_probe_obj"
    "$GATE_TC/usr/bin/clang" -target aarch64-apple-darwin -arch arm64 \
        -mmacosx-version-min=10.15 -isysroot "$EDEN_SYSROOT" \
        "$_probe_obj" "$ARM64_FDN" \
        "$EDEN_SYSROOT/usr/lib/libobjc.A.dylib" \
        "$EDEN_SYSROOT/usr/lib/libSystem.B.dylib" \
        -o "$_probe_bin"
    gate_verify_bin "$_a" "$_probe_bin"

    gate_info "[$_a] Staging probe & guest runner into $EDEN_SYSROOT"
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_probe_bin" "$EDEN_SYSROOT/usr/local/bin/HB-APP-SHARED-FOUNDATION-PARITY-probe"
    cp -f "$SCRIPT_DIR/HB-APP-shared-foundation-parity-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-foundation-parity-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-SHARED-FOUNDATION-PARITY-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-APP-shared-foundation-parity-gate.sh"

    gate_info "[$_a] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_a" --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[$_a] Booting QEMU arm64 HVF and running Foundation parity probe"
    run_qemu_probe "$_a" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
    gate_diff_compare "$HOST_OUT" "$_outdir/eden.out" "APP-SHARED-FOUNDATION-1-$_a"
done

echo "FAILS=0"
gate_info "ALL PASS (arches=$GATE_ARCHES)"
