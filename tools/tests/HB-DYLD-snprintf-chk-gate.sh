#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-DYLD-snprintf-chk-gate.sh
# Ticket: P0-CF-REEXPORTS (part 3)
#
# Verifies that /usr/lib/dyld's ___snprintf_chk / _snprintf implementation
# does not self-recurse into ___snprintf_chk:
#   1. Host macOS reference: __snprintf_chk and snprintf format correctly
#      against host libSystem.
#   2. Static binary inspection (arm64 & amd64): verify-bin.sh passes and
#      otool disassembly of ___snprintf_chk and _snprintf has zero recursive
#      branches/calls to ___snprintf_chk.
#   3. Live arm64 HVF guest proof (arm64 only; never boots amd64 VM):
#      - Launching a probe binary with an intentionally missing dylib triggers
#        dyld::halt() -> dyld2.cpp snprintf(buf, sizeof(buf), "dyld: %s\n", ...).
#        dyld must print "dyld: Library not loaded:" and abort cleanly (SIGABRT,
#        rc=134), NOT crash with SIGSEGV (rc=139) from ___snprintf_chk stack
#        exhaustion.
#      - Launching a normal CoreFoundation-linked binary succeeds (rc=0).
#
# Usage:
#   sh tools/tests/HB-DYLD-snprintf-chk-gate.sh [--arch arm64|amd64] [--host-only] [--guest]

set -eu

run_guest_gate() {
    HALT_PROBE="${HALT_PROBE:-/usr/local/bin/HB-DYLD-snprintf-chk-halt-probe}"
    OK_PROBE="${OK_PROBE:-/usr/local/bin/HB-DYLD-snprintf-chk-ok-probe}"
    HALT_OUT="/tmp/hb-dyld-halt.out"
    OK_OUT="/tmp/hb-dyld-ok.out"

    if [ ! -x "$HALT_PROBE" ] || [ ! -x "$OK_PROBE" ]; then
        echo "CHECK guest_probes_present: 0"
        echo "DYLD-SNPRINTF-FAIL reason=missing_probe"
        exit 1
    fi
    echo "CHECK guest_probes_present: 1"

    OK_RC=0
    "$OK_PROBE" >"$OK_OUT" 2>&1 || OK_RC=$?
    echo "CHECK guest_ok_probe_rc: $OK_RC"
    cat "$OK_OUT" || true

    HALT_RC=0
    "$HALT_PROBE" >"$HALT_OUT" 2>&1 || HALT_RC=$?
    echo "CHECK guest_dyld_halt_rc: $HALT_RC"
    if [ -s "$HALT_OUT" ]; then
        echo "--- HALT PROBE OUTPUT ---"
        cat "$HALT_OUT" || true
    fi

    # 139 = 128 + 11 (SIGSEGV); 134 = 128 + 6 (SIGABRT)
    if [ "$HALT_RC" -eq 139 ]; then
        echo "CHECK guest_dyld_halt_no_sigsegv: 0"
    elif [ "$HALT_RC" -eq 134 ]; then
        echo "CHECK guest_dyld_halt_no_sigsegv: 1"
    else
        echo "CHECK guest_dyld_halt_no_sigsegv: 0"
    fi

    if [ "$OK_RC" -eq 0 ] && [ "$HALT_RC" -eq 134 ]; then
        echo "DYLD-SNPRINTF-GUEST-PASS ok_rc=$OK_RC halt_rc=$HALT_RC"
        exit 0
    fi
    echo "DYLD-SNPRINTF-GUEST-FAIL ok_rc=$OK_RC halt_rc=$HALT_RC"
    exit 1
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
GATE_REQUIRE_TC=0
. "$SCRIPT_DIR/lib/gate-common.sh"

gate_init "DYLD-snprintf-chk" "$@"

FAILS=0

check_emit() {
    _key="$1"
    _val="$2"
    printf 'CHECK %s: %s\n' "$_key" "$_val"
}

resolve_qemu_arm64() {
    if [ -n "${EDEN_QEMU_BIN:-}" ] && [ -x "$EDEN_QEMU_BIN" ]; then
        echo "$EDEN_QEMU_BIN"
        return 0
    fi
    if command -v qemu-system-aarch64 >/dev/null 2>&1; then
        command -v qemu-system-aarch64
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/qemu-system-aarch64" ]; then
            echo "$_dir/qemu-system-aarch64"
            return 0
        fi
    done
    gate_die "Required tool not found: qemu-system-aarch64 (set EDEN_QEMU_BIN)"
}

resolve_edk2_arm64() {
    if [ -n "${EDEN_EDK2_FD:-}" ] && [ -f "$EDEN_EDK2_FD" ]; then
        echo "$EDEN_EDK2_FD"
        return 0
    fi
    if [ -n "${LADDER_FW:-}" ] && [ -f "$LADDER_FW" ]; then
        echo "$LADDER_FW"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/edk2-aarch64-code.fd" ]; then
            echo "$_dir/edk2-aarch64-code.fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: edk2-aarch64-code.fd (set EDEN_EDK2_FD)"
}

check_host_reference() {
    gate_info "Host macOS reference: __snprintf_chk and snprintf"
    _host_c="$GATE_OUT/host_snprintf_ref.c"
    _host_bin="$GATE_OUT/host_snprintf_ref"
    _host_sdk=$(xcrun --show-sdk-path)

    cat >"$_host_c" <<'EOF'
#include <stdio.h>
#include <string.h>

extern int __snprintf_chk(char *str, size_t maxlen, int flag, size_t slen,
                          const char *format, ...);

int main(void) {
    char buf[64];
    int n1 = __snprintf_chk(buf, sizeof(buf), 0, sizeof(buf),
                            "dyld: %s (%d, 0x%x)\n", "Library not loaded", -7, 0x2aU);
    if (n1 != (int)strlen(buf) ||
        strcmp(buf, "dyld: Library not loaded (-7, 0x2a)\n") != 0) {
        fprintf(stderr, "FAIL __snprintf_chk: n=%d buf=%s\n", n1, buf);
        return 1;
    }

    char small[8];
    int n2 = snprintf(small, sizeof(small), "dyld: %s", "abcdefghi");
    if (n2 != 15 || strcmp(small, "dyld: a") != 0) {
        fprintf(stderr, "FAIL snprintf trunc: n=%d buf=%s\n", n2, small);
        return 1;
    }

    int n3 = __snprintf_chk(NULL, 0, 0, (size_t)-1, "hello %s", "world");
    if (n3 != 11) {
        fprintf(stderr, "FAIL __snprintf_chk zero-len: n=%d\n", n3);
        return 1;
    }
    return 0;
}
EOF

    if xcrun clang -O2 -Wall -Wextra -Werror -isysroot "$_host_sdk" "$_host_c" -o "$_host_bin" &&
       "$_host_bin"; then
        check_emit "host_snprintf_chk_reference" "1"
    else
        check_emit "host_snprintf_chk_reference" "0"
        FAILS=$((FAILS + 1))
    fi
}

check_static_dyld() {
    _arch_req="$1"
    gate_arch_vars "$_arch_req"
    gate_info "Checking staged /usr/lib/dyld for ${EDEN_ARCH}"

    _dyld_bin="${EDEN_SYSROOT}/usr/lib/dyld"
    if [ ! -f "$_dyld_bin" ]; then
        check_emit "dyld_exists_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
        return 1
    fi
    check_emit "dyld_exists_${EDEN_ARCH}" "1"

    if sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$EDEN_ARCH" "$_dyld_bin" >"$GATE_OUT/verify-bin-${EDEN_ARCH}.log" 2>&1; then
        check_emit "dyld_verify_bin_${EDEN_ARCH}" "1"
    else
        cat "$GATE_OUT/verify-bin-${EDEN_ARCH}.log" >&2
        check_emit "dyld_verify_bin_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
    fi

    _dis="$GATE_OUT/dyld-snprintf-${EDEN_ARCH}.dis"
    if ! /usr/bin/python3 - "$_dyld_bin" "$_dis" <<'PY'
import re, subprocess, sys

dyld_bin, out_path = sys.argv[1], sys.argv[2]

def extract_fn(sym):
    p = subprocess.run(["otool", "-tv", "-p", sym, dyld_bin],
                       capture_output=True, text=True, check=True)
    body = []
    in_fn = False
    for line in p.stdout.splitlines():
        if line.startswith(f"{sym}:"):
            in_fn = True
            body.append(line)
            continue
        if in_fn:
            if re.match(r"^[A-Za-z_.$][A-Za-z0-9_.$]*:$", line):
                break
            body.append(line)
    return body

snprintf_body = extract_fn("_snprintf")
chk_body = extract_fn("___snprintf_chk")

with open(out_path, "w") as f:
    if snprintf_body:
        f.write("\n".join(snprintf_body) + "\n")
    if chk_body:
        f.write("\n".join(chk_body) + "\n")

if not snprintf_body and not chk_body:
    print("ERROR: neither _snprintf nor ___snprintf_chk found in otool disassembly", file=sys.stderr)
    sys.exit(2)

bad = []
for line in snprintf_body[1:]:
    if re.search(r"\b(bl|b|callq?|jmpq?)\s+(_snprintf|___snprintf_chk)\b", line):
        bad.append(f"_snprintf -> {line}")
for line in chk_body[1:]:
    if re.search(r"\b(bl|b|callq?|jmpq?)\s+___snprintf_chk\b", line):
        bad.append(f"___snprintf_chk -> {line}")

if bad:
    for item in bad:
        print(f"RECURSION: {item}", file=sys.stderr)
    sys.exit(1)
sys.exit(0)
PY
    then
        check_emit "dyld_no_self_recursion_${EDEN_ARCH}" "0"
        FAILS=$((FAILS + 1))
    else
        check_emit "dyld_no_self_recursion_${EDEN_ARCH}" "1"
    fi
}

run_qemu_dyld_arm64() {
    _esp="$1"
    _hfs="$2"
    _outdir="$3"
    _timeout="$4"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"

    _qemu=$(resolve_qemu_arm64)
    _bios=$(resolve_edk2_arm64)

    /usr/bin/python3 - "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, timeout_s = sys.argv[1:9]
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
    "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
    "-serial", "stdio",
]

guest_cmd = "sh /usr/local/bin/HB-DYLD-snprintf-chk-gate.sh --guest; echo DYLD_GATE_END_RC=$?"

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
login_time = 0.0
nudged = False
start = time.monotonic()
done = False
fatal_reason = None
end_re = re.compile(r"DYLD_GATE_END_RC=(\d+)")
login_re = re.compile(r"(?:^|\n)[^\n]*login:\s*", re.MULTILINE)
prompt_re = re.compile(r"(root@localhost|~ #|~#)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if "cannot mount root" in text or "panic(" in text:
                fatal_reason = "kernel_boot_failure"
                break
            if not logged_in and login_re.search(text):
                logged_in = True
                login_pos = len(text)
                login_time = time.monotonic()
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.4)
            elif logged_in and not sent_cmds and prompt_re.search(text[login_pos:]):
                sent_cmds = True
                time.sleep(0.5)
                proc.stdin.write((guest_cmd + "\n").encode("utf-8"))
                proc.stdin.flush()
            if sent_cmds and end_re.search(text):
                time.sleep(0.5)
                done = True
                break
        elif logged_in and not sent_cmds and not nudged and (time.monotonic() - login_time > 5.0):
            nudged = True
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

for line in clean.splitlines():
    if line.startswith(("CHECK ", "DYLD-SNPRINTF-", "DYLD_GATE_END_RC=", "dyld:", "OK_PROBE_PASS")):
        print(line)
    elif "SIGSEGV" in line or "killed by signal 11" in line or "EXC_BAD_ACCESS" in line:
        print(f"SERIAL_FAULT: {line}")

elapsed = time.monotonic() - start
has_dyld_msg = "dyld: Library not loaded:" in clean
has_sigsegv = ("SIGSEGV" in clean) or ("killed by signal 11" in clean)
print(f"CHECK guest_dyld_halt_msg: {1 if has_dyld_msg else 0}")
print(f"CHECK guest_serial_no_sigsegv: {0 if has_sigsegv else 1}")
print(f"CHECK guest_boot_elapsed_s: {elapsed:.1f}")

if fatal_reason:
    print(f"DYLD-GATE-FAIL reason={fatal_reason} elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if not done:
    print(f"DYLD-GATE-FAIL reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if not has_dyld_msg or has_sigsegv or "DYLD-SNPRINTF-GUEST-PASS" not in clean or "DYLD_GATE_END_RC=0" not in clean:
    print(f"DYLD-GATE-FAIL reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"DYLD-QEMU-PASS [arm64] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

check_guest_arm64() {
    gate_arch_vars "arm64"
    _outdir="$GATE_OUT/arm64"
    mkdir -p "$_outdir"

    _tc_clang="${GATE_TC}/usr/bin/clang"
    if [ ! -x "$_tc_clang" ]; then
        gate_die "Toolchain clang not found at $_tc_clang"
    fi

    # 1. Build a tiny dummy dylib (NOT staged into sysroot) so halt_probe links
    #    against /usr/lib/libeden_dyld_missing_probe.dylib and reliably triggers
    #    dyld::halt() -> snprintf(buf, sizeof(buf), "dyld: %s\n", message).
    _dummy_c="$_outdir/dummy_missing.c"
    _dummy_dylib="$_outdir/libeden_dyld_missing_probe.dylib"
    cat >"$_dummy_c" <<'EOF'
int eden_dyld_missing_probe_sym(void) { return 42; }
EOF
    "$_tc_clang" -target aarch64-apple-darwin -arch arm64 -mmacosx-version-min=10.15 \
        -isysroot "$EDEN_SDK" -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" \
        -shared -Wl,-install_name,/usr/lib/libeden_dyld_missing_probe.dylib \
        -Wno-incompatible-sysroot "$_dummy_c" -o "$_dummy_dylib"

    _halt_c="$_outdir/halt_probe.c"
    _halt_bin="$_outdir/HB-DYLD-snprintf-chk-halt-probe"
    cat >"$_halt_c" <<'EOF'
extern int eden_dyld_missing_probe_sym(void);
int main(void) { return eden_dyld_missing_probe_sym(); }
EOF
    "$_tc_clang" -target aarch64-apple-darwin -arch arm64 -mmacosx-version-min=10.15 \
        -isysroot "$EDEN_SDK" -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" \
        -L"$_outdir" -leden_dyld_missing_probe \
        -Wno-incompatible-sysroot "$_halt_c" -o "$_halt_bin"

    # 2. Build a normal CoreFoundation-linked binary to confirm clean launch.
    _ok_c="$_outdir/ok_probe.c"
    _ok_bin="$_outdir/HB-DYLD-snprintf-chk-ok-probe"
    cat >"$_ok_c" <<'EOF'
#include <stdio.h>
#include <CoreFoundation/CoreFoundation.h>
int main(void) {
    CFStringRef s = CFSTR("dyld-ok");
    if (CFStringGetLength(s) != 7) return 1;
    puts("OK_PROBE_PASS");
    return 0;
}
EOF
    "$_tc_clang" -target aarch64-apple-darwin -arch arm64 -mmacosx-version-min=10.15 \
        -isysroot "$EDEN_SDK" \
        -iframework "$EDEN_SYSROOT/System/Library/Frameworks" \
        -F"$EDEN_SYSROOT/System/Library/Frameworks" \
        -L"$EDEN_SYSROOT/usr/lib" -L"$EDEN_SYSROOT/usr/lib/system" \
        -framework CoreFoundation \
        -Wno-incompatible-sysroot "$_ok_c" -o "$_ok_bin"

    gate_info "[arm64] Staging probes and building cold boot image"
    if ! mkdir -p "$GATE_COORD" 2>/dev/null; then
        GATE_LOCK="$GATE_BUILD/.buildlock"
    fi
    gate_acquire_lock
    mkdir -p "$EDEN_SYSROOT/usr/local/bin"
    cp -f "$_halt_bin" "$EDEN_SYSROOT/usr/local/bin/HB-DYLD-snprintf-chk-halt-probe"
    cp -f "$_ok_bin" "$EDEN_SYSROOT/usr/local/bin/HB-DYLD-snprintf-chk-ok-probe"
    cp -f "$SCRIPT_DIR/HB-DYLD-snprintf-chk-gate.sh" "$EDEN_SYSROOT/usr/local/bin/HB-DYLD-snprintf-chk-gate.sh"
    chmod +x \
        "$EDEN_SYSROOT/usr/local/bin/HB-DYLD-snprintf-chk-halt-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-DYLD-snprintf-chk-ok-probe" \
        "$EDEN_SYSROOT/usr/local/bin/HB-DYLD-snprintf-chk-gate.sh"

    sh "$GATE_ROOT/tools/mkimage.sh" --arch arm64 --format real \
        --root "$EDEN_SYSROOT" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify >"$_outdir/mkimage.log" 2>&1
    gate_release_lock

    gate_info "[arm64] Booting QEMU HVF to test dyld::halt() snprintf path"
    if run_qemu_dyld_arm64 "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180; then
        check_emit "guest_arm64_dyld_pass" "1"
    else
        check_emit "guest_arm64_dyld_pass" "0"
        FAILS=$((FAILS + 1))
    fi
}

check_host_reference

if [ "$GATE_HOST_ONLY" -eq 0 ]; then
    for _a in $GATE_ARCHES; do
        check_static_dyld "$_a"
        if [ "$_a" = "arm64" ] && [ "${DYLD_SKIP_GUEST:-0}" != "1" ]; then
            check_guest_arm64
        fi
    done
fi

check_emit "fails" "$FAILS"
if [ "$FAILS" -ne 0 ]; then
    gate_die "DYLD-snprintf-chk failed (FAILS=$FAILS)"
fi
echo "PASS: HB-DYLD-snprintf-chk-gate (FAILS=0)"
exit 0
