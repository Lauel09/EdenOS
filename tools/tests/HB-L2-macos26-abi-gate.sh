#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L2-macos26-abi-gate.sh — Dual-arch (arm64 + amd64) macOS 26 / Homebrew dyld ABI gate.
# Verifies:
#  1. Host macOS probe golden (LDAP C ABI, lzma_mt_block_size + MT roundtrip SHA-256, os_log/os_signpost).
#  2. Static dual-arch ABI parity on sysroot-arm64 & sysroot-amd64 against host macOS SDK .tbd stubs.
#  3. Live guest execution on arm64 (qemu-system-aarch64 HVF) and amd64 (qemu-system-x86_64 TCG).
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
HOST_SDK=${HOST_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
BREW_PREFIX=${BREW_PREFIX:-/opt/homebrew}

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

WORK=$(mktemp -d /tmp/hb-l2-abi-gate.XXXXXX)
trap 'rm -rf "$WORK"' EXIT

PROBE_SRC="$ROOT/tools/tests/HB-L2-macos26-abi-gate.c"
FAILS=0

pass() { printf "  PASS  %s\n" "$1"; }
fail() { printf "  FAIL  %s\n" "$1"; FAILS=$((FAILS + 1)); }

echo "=== [1/4] Host macOS probe ==="
HOST_BIN="$WORK/probe-host"
clang -mmacosx-version-min=15.0 -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" \
    -I"$BREW_PREFIX/opt/xz/include" \
    -L"$BREW_PREFIX/opt/xz/lib" -Wl,-rpath,"$BREW_PREFIX/opt/xz/lib" \
    -framework LDAP -llzma \
    "$PROBE_SRC" -o "$HOST_BIN"

HOST_OUT=$("$HOST_BIN" --host)
echo "$HOST_OUT" | sed 's/^/  [host] /'
HOST_SHA=$(echo "$HOST_OUT" | sed -n 's/.*sha256=\([0-9a-f]\{64\}\).*/\1/p')
HOST_MT_BS=$(echo "$HOST_OUT" | sed -n 's/.*mt_bs=\([0-9]*\).*/\1/p')
if echo "$HOST_OUT" | grep -q "^HB_L2_PROBE_DONE fails=0$" && [ -n "$HOST_SHA" ] && [ -n "$HOST_MT_BS" ]; then
    pass "Host probe passed (mt_bs=$HOST_MT_BS sha256=${HOST_SHA:0:16}...)"
else
    fail "Host probe failed"
    exit 1
fi

verify_static_arch() {
    local arch="$1"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    echo "=== [2/4] Static ABI & TBD parity ($arch: $sysroot) ==="

    python3 - "$arch" "$sysroot" "$HOST_SDK" "$BREW_PREFIX" <<'PY'
import os, re, subprocess, sys

arch, sysroot, sdk, brew = sys.argv[1:5]
fails = 0

def ok(msg): print(f"  PASS  [{arch}] {msg}")
def bad(msg):
    global fails
    print(f"  FAIL  [{arch}] {msg}")
    fails += 1

def nm_exports(path):
    out = subprocess.check_output(["nm", "-gU", path], text=True)
    return set(ln.split()[-1] for ln in out.splitlines() if ln.strip())

def parse_tbd(path):
    txt = open(path).read()
    syms = set()
    for m in re.finditer(r"symbols:\s*\[(.*?)\]", txt, re.S):
        for s in m.group(1).split(","):
            s = s.strip().strip("'\"")
            if s: syms.add(s)
    for m in re.finditer(r"objc-classes:\s*\[(.*?)\]", txt, re.S):
        for c in m.group(1).split(","):
            c = c.strip().strip("'\"")
            if c:
                syms.add(f"_OBJC_CLASS_$_{c}")
                syms.add(f"_OBJC_METACLASS_$_{c}")
    return syms

# 1. LDAP.framework
ldap_bin = os.path.join(sysroot, "System/Library/Frameworks/LDAP.framework/Versions/A/LDAP")
if not os.path.isfile(ldap_bin):
    bad(f"missing {ldap_bin}")
else:
    ot = subprocess.check_output(["otool", "-L", ldap_bin], text=True)
    if "/System/Library/Frameworks/LDAP.framework/Versions/A/LDAP (compatibility version 1.0.0, current version 2.4.0)" in ot:
        ok("LDAP.framework install name + versions (1.0.0 / 2.4.0)")
    else:
        bad(f"LDAP.framework wrong install_name/versions: {ot.splitlines()[1:2]}")
    tbd_ldap = parse_tbd(os.path.join(sdk, "System/Library/Frameworks/LDAP.framework/Versions/A/LDAP.tbd"))
    got_ldap = nm_exports(ldap_bin)
    miss = sorted(tbd_ldap - got_ldap)
    if not miss:
        ok(f"LDAP.framework exports {len(got_ldap)}/{len(tbd_ldap)} host LDAP.tbd symbols")
    else:
        bad(f"LDAP.framework missing {len(miss)} symbols: {miss[:10]}")

# 2. liblzma.5.dylib
lzma_bin = os.path.join(sysroot, "usr/lib/liblzma.5.dylib")
if not os.path.isfile(lzma_bin):
    bad(f"missing {lzma_bin}")
else:
    ot = subprocess.check_output(["otool", "-L", lzma_bin], text=True)
    if "/usr/lib/liblzma.5.dylib (compatibility version 6.0.0, current version 6.3.0)" in ot:
        ok("liblzma.5.dylib install name + versions (6.0.0 / 6.3.0)")
    else:
        bad(f"liblzma.5.dylib wrong install_name/versions: {ot.splitlines()[1:2]}")
    tbd_lzma = parse_tbd(os.path.join(sdk, "usr/lib/liblzma.5.tbd"))
    got_lzma = nm_exports(lzma_bin)
    req_modern = {
        "_lzma_mt_block_size", "_lzma_stream_encoder_mt", "_lzma_stream_decoder_mt",
        "_lzma_bcj_arm64_encode", "_lzma_bcj_arm64_decode",
        "_lzma_bcj_riscv_encode", "_lzma_bcj_riscv_decode",
        "_lzma_bcj_x86_encode", "_lzma_bcj_x86_decode",
    }
    miss_tbd = sorted(tbd_lzma - got_lzma)
    miss_mod = sorted(req_modern - got_lzma)
    if not miss_tbd and not miss_mod:
        ok(f"liblzma.5.dylib exports {len(got_lzma)} symbols (107/107 SDK + lzma_mt_block_size + 6 BCJ)")
    else:
        bad(f"liblzma.5.dylib missing tbd={miss_tbd[:5]} modern={miss_mod}")

# 3. libSystem.B.dylib re-exports + libsystem_trace.dylib
libsys = os.path.join(sysroot, "usr/lib/libSystem.B.dylib")
ot_l = subprocess.check_output(["otool", "-l", libsys], text=True)
reexports = re.findall(r"LC_REEXPORT_DYLIB.*?name\s+(\S+)", ot_l, re.S)
req_six = [
    "/usr/lib/system/libsystem_oslog.dylib",
    "/usr/lib/system/libsystem_sysctl.dylib",
    "/usr/lib/system/libsystem_telemetry.dylib",
    "/usr/lib/system/libsystem_trust.dylib",
    "/usr/lib/system/libsystem_util.dylib",
    "/usr/lib/system/libsystem_voucher.dylib",
]
missing_re = [r for r in req_six if r not in reexports]
missing_disk = [r for r in reexports if not os.path.exists(os.path.join(sysroot, r.lstrip("/")))]
if not missing_re and not missing_disk:
    ok(f"libSystem.B.dylib re-exports all 6 target sub-dylibs ({len(reexports)}/{len(reexports)} on disk)")
else:
    bad(f"libSystem.B.dylib missing_re={missing_re} missing_disk={missing_disk}")

trace_bin = os.path.join(sysroot, "usr/lib/system/libsystem_trace.dylib")
tbd_trace = parse_tbd(os.path.join(sdk, "usr/lib/system/libsystem_trace.tbd"))
got_trace = nm_exports(trace_bin)
miss_tr = sorted(tbd_trace - got_trace)
if not miss_tr:
    ok(f"libsystem_trace.dylib exports {len(tbd_trace)}/{len(tbd_trace)} host SDK symbols+classes")
else:
    bad(f"libsystem_trace.dylib missing {len(miss_tr)}: {miss_tr[:10]}")

sys.exit(0 if fails == 0 else 1)
PY
    if [ $? -ne 0 ]; then
        FAILS=$((FAILS + 1))
    fi
}

build_guest_probe() {
    local arch="$1"
    local clang_arch="$arch"
    [ "$arch" = "amd64" ] && clang_arch="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local out_bin="$WORK/probe-$arch"

    clang -arch "$clang_arch" -mmacosx-version-min=15.0 -Wno-deprecated-declarations \
        -isysroot "$HOST_SDK" \
        -I"$sysroot/usr/include" \
        -Wl,-syslibroot,"$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" \
        -framework LDAP -llzma -lSystem \
        "$PROBE_SRC" -o "$out_bin"
    echo "$out_bin"
}

run_qemu_serial_gate() {
    local arch="$1"
    local serial="$2"
    local qerr="$3"
    local cmds="$4"
    local timeout_s="$5"
    local done_marker="$6"
    shift 6
    python3 - "$serial" "$qerr" "$cmds" "$timeout_s" "$done_marker" "$@" <<'PY'
import os, re, select, subprocess, sys, time

serial_path, qerr_path, cmd_path, timeout_s, done_marker = sys.argv[1:6]
argv = sys.argv[6:]
timeout = float(timeout_s)

cmds = [ln.rstrip("\r\n") for ln in open(cmd_path, encoding="utf-8") if ln.strip()]
logf = open(serial_path, "wb", buffering=0)
errf = open(qerr_path, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)

def clean(b):
    s = b.decode("utf-8", "replace").replace("\r", "")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

buf = bytearray()
sent_login = False
cmd_idx = 0
last_send = 0.0
t0 = time.time()
rc = 1
reason = "timeout"

try:
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None:
            reason = f"qemu exited ({proc.returncode})"
            break
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            chunk = os.read(fd, 4096)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = clean(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            reason = "kernel panic detected"
            break
        if re.search(rf"^{re.escape(done_marker)}$", txt, re.M):
            rc = 0
            reason = "gate commands completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode())
            proc.stdin.flush()
            cmd_idx = 1
            last_send = time.time()
        elif sent_login and cmd_idx < len(cmds):
            gap = 12.0 if "HB-L2-macos26-abi-probe" in cmds[cmd_idx - 1] else 5.0
            if (time.time() - last_send) >= gap:
                proc.stdin.write((cmds[cmd_idx] + "\n").encode())
                proc.stdin.flush()
                cmd_idx += 1
                last_send = time.time()
finally:
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except Exception:
        try:
            proc.kill()
            proc.wait(timeout=2)
        except Exception:
            pass
    logf.close()
    errf.close()

print(f"  QEMU_RUN rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
}

run_guest_arm64() {
    echo "=== [3/4] Live arm64 guest verification (qemu-system-aarch64 HVF) ==="
    local sysroot="$BUILD_ROOT/sysroot-arm64"
    local base="$BUILD_ROOT/sysroot-arm64-good"
    [ -d "$base" ] || base="$sysroot"
    local probe_bin
    probe_bin=$(build_guest_probe arm64)

    local clone="$WORK/sysroot-arm64-clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"

    # Overlay our freshly staged owned-scope binaries from sysroot-arm64
    rm -rf "$clone/System/Library/Frameworks/LDAP.framework"
    cp -R "$sysroot/System/Library/Frameworks/LDAP.framework" "$clone/System/Library/Frameworks/LDAP.framework"
    cp -f "$sysroot/usr/lib/liblzma.5.dylib" "$clone/usr/lib/liblzma.5.dylib"
    ln -sfn liblzma.5.dylib "$clone/usr/lib/liblzma.dylib"
    for l in libsystem_oslog libsystem_sysctl libsystem_telemetry libsystem_trust libsystem_util libsystem_voucher; do
        cp -f "$sysroot/usr/lib/system/$l.dylib" "$clone/usr/lib/system/$l.dylib"
    done
    mkdir -p "$clone/usr/local/bin"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L2-macos26-abi-probe"
    chmod 755 "$clone/usr/local/bin/HB-L2-macos26-abi-probe"

    # Stage unmodified Homebrew curl + its Homebrew dylibs into /opt/homebrew for live dyld check
    if [ -x "$BREW_PREFIX/opt/curl/bin/curl" ]; then
        mkdir -p "$clone/opt/homebrew/opt/curl/bin"
        cp -f "$BREW_PREFIX/opt/curl/bin/curl" "$clone/opt/homebrew/opt/curl/bin/curl"
        chmod 755 "$clone/opt/homebrew/opt/curl/bin/curl"
        for d in \
            opt/curl/lib/libcurl.4.dylib \
            opt/libnghttp3/lib/libnghttp3.9.dylib \
            opt/libngtcp2/lib/libngtcp2_crypto_ossl.0.dylib \
            opt/libngtcp2/lib/libngtcp2.16.dylib \
            opt/libnghttp2/lib/libnghttp2.14.dylib \
            opt/libssh2/lib/libssh2.1.dylib \
            opt/libpsl/lib/libpsl.5.dylib \
            opt/openssl@4/lib/libssl.4.dylib \
            opt/openssl@4/lib/libcrypto.4.dylib \
            opt/zstd/lib/libzstd.1.dylib \
            opt/brotli/lib/libbrotlidec.1.dylib \
            opt/brotli/lib/libbrotlicommon.1.dylib \
            opt/libunistring/lib/libunistring.5.dylib \
            opt/libidn2/lib/libidn2.0.dylib \
            opt/gettext/lib/libintl.8.dylib; do
            if [ -f "$BREW_PREFIX/$d" ]; then
                mkdir -p "$clone/opt/homebrew/$(dirname "$d")"
                cp -fL "$BREW_PREFIX/$d" "$clone/opt/homebrew/$d"
                chmod 755 "$clone/opt/homebrew/$d"
            fi
        done
    fi

    local img_base="$WORK/eden-arm64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [arm64] Building temp arm64 image..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --root "$clone" --boot-args "serial=3" -o "${img_base}.img" ) > "$WORK/mkimage-arm64.log" 2>&1 || {
        fail "[arm64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-arm64.log"
        return 1
    }

    local qemu="${QEMU_AARCH64:-/opt/homebrew/bin/qemu-system-aarch64}"
    local fw="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/arm64-serial.log"
    local qerr="$WORK/arm64-qemu.stderr"
    local cmds="$WORK/arm64-cmds.txt"

    cat > "$cmds" <<'EOF'
root
uname -a
/usr/local/bin/HB-L2-macos26-abi-probe
DYLD_PRINT_LIBRARIES=1 /opt/homebrew/opt/curl/bin/curl --version 2>&1 | head -n 40
echo "HB_L2_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate arm64 "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "HB_L2_ARM64_GATE_DONE" \
        "$qemu" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 1 \
        -bios "$fw" \
        -drive "if=none,id=esp,format=raw,file=$esp" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device -display none -monitor none -no-reboot -no-shutdown \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$hfs" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -serial stdio || true

    local clean_log="$WORK/arm64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(PROBE_|HB_L2_|Darwin |curl |dyld:|Library not loaded:|  Reason:|  tried:)" "$clean_log" | head -n 50 | sed 's/^/  [arm64-guest] /' || true

    if grep -q "^PROBE_LDAP=OK" "$clean_log"; then pass "[arm64] guest LDAP.framework C ABI"; else fail "[arm64] guest LDAP.framework C ABI"; fi
    if grep -q "sha256=$HOST_SHA" "$clean_log" && grep -q "mt_bs=$HOST_MT_BS" "$clean_log"; then
        pass "[arm64] guest liblzma MT roundtrip exact SHA-256 + mt_bs parity vs host"
    else
        fail "[arm64] guest liblzma MT roundtrip mismatch vs host ($HOST_SHA / $HOST_MT_BS)"
    fi
    if grep -q "^PROBE_TRACE=OK" "$clean_log"; then pass "[arm64] guest os_log/os_signpost runtime"; else fail "[arm64] guest os_log/os_signpost runtime"; fi
    if grep -q "^PROBE_REEXPORTS=OK count=6$" "$clean_log"; then pass "[arm64] guest all 6 libsystem_* re-exports resolved via dyld"; else fail "[arm64] guest libsystem_* re-exports"; fi
    if grep -q "^HB_L2_PROBE_DONE fails=0$" "$clean_log"; then pass "[arm64] guest overall 0 fails"; else fail "[arm64] guest overall fails != 0"; fi
}

run_guest_amd64() {
    echo "=== [4/4] Live amd64 guest verification (qemu-system-x86_64) ==="
    local sysroot="$BUILD_ROOT/sysroot-amd64"
    local probe_bin
    probe_bin=$(build_guest_probe amd64)

    local clone="$WORK/sysroot-amd64-clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    mkdir -p "$clone/usr/local/bin"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L2-macos26-abi-probe"
    chmod 755 "$clone/usr/local/bin/HB-L2-macos26-abi-probe"

    local img_base="$WORK/eden-amd64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [amd64] Building temp x86_64 image from sysroot-amd64..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch x86_64 --format real --root "$clone" -o "${img_base}.img" ) > "$WORK/mkimage-amd64.log" 2>&1 || {
        fail "[amd64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-amd64.log"
        return 1
    }

    local qemu="${QEMU:-/opt/homebrew/bin/qemu-system-x86_64}"
    local fw="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/amd64-serial.log"
    local qerr="$WORK/amd64-qemu.stderr"
    local cmds="$WORK/amd64-cmds.txt"

    cat > "$cmds" <<'EOF'
root
uname -a
/usr/local/bin/HB-L2-macos26-abi-probe
echo "HB_L2_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate amd64 "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-300}" "HB_L2_AMD64_GATE_DONE" \
        "$qemu" -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$esp,format=raw,file.locking=off" \
        -drive "file=$hfs,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$fw" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true

    local clean_log="$WORK/amd64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(PROBE_|HB_L2_|Darwin )" "$clean_log" | sed 's/^/  [amd64-guest] /' || true

    if grep -q "^PROBE_LDAP=OK" "$clean_log"; then pass "[amd64] guest LDAP.framework C ABI"; else fail "[amd64] guest LDAP.framework C ABI"; fi
    if grep -q "sha256=$HOST_SHA" "$clean_log" && grep -q "mt_bs=$HOST_MT_BS" "$clean_log"; then
        pass "[amd64] guest liblzma MT roundtrip exact SHA-256 + mt_bs parity vs host"
    else
        fail "[amd64] guest liblzma MT roundtrip mismatch vs host ($HOST_SHA / $HOST_MT_BS)"
    fi
    if grep -q "^PROBE_TRACE=OK" "$clean_log"; then pass "[amd64] guest os_log/os_signpost runtime"; else fail "[amd64] guest os_log/os_signpost runtime"; fi
    if grep -q "^PROBE_REEXPORTS=OK count=6$" "$clean_log"; then pass "[amd64] guest all 6 libsystem_* re-exports resolved via dyld"; else fail "[amd64] guest libsystem_* re-exports"; fi
    if grep -q "^HB_L2_PROBE_DONE fails=0$" "$clean_log"; then pass "[amd64] guest overall 0 fails"; else fail "[amd64] guest overall fails != 0"; fi
}

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_static_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_static_arch amd64
fi
if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_amd64
fi

echo "=== HB-L2-macos26-abi-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
