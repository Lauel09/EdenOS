#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# P8-WEB-1-jsc-gate.sh -- Dual-arch (arm64 + amd64) verification gate for
# upstream WebKit JavaScriptCore.framework (JSCOnly 4-tier JIT + BBQ/OMG Wasm).
#
# Usage: tools/tests/P8-WEB-1-jsc-gate.sh [--arch arm64|amd64|both]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
PROBE_SRC="$ROOT/tools/tests/P8-WEB-1-jsc-probe.m"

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

WORK=$(mktemp -d /tmp/p8-web-1-jsc-gate.XXXXXX)
CREATED_X86_ALLOW=0
cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
    fi
    rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

FAILS=0
pass() { printf "  PASS  %s\n" "$1"; }
fail() { printf "  FAIL  %s\n" "$1"; FAILS=$((FAILS + 1)); }

echo "=== [1/4] Host macOS baseline probe ==="
HOST_BIN="$WORK/probe-host"
clang -fobjc-arc -O2 -Wall -Wextra -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" \
    -framework Foundation -framework CoreFoundation -framework JavaScriptCore \
    "$PROBE_SRC" -o "$HOST_BIN"

HOST_OUT=$("$HOST_BIN" --iters=5000000)
echo "$HOST_OUT" | sed 's/^/  [host] /'
if echo "$HOST_OUT" | grep -q "^P8_WEB_1_JSC_PROBE_DONE fails=0$"; then
    pass "Host macOS baseline probe (4/4 checks, fails=0)"
else
    fail "Host macOS baseline probe failed"
    exit 1
fi

HOST_TA_CRC=$(echo "$HOST_OUT" | grep "^PROBE_PASS C_ES2024_FEATURES " | grep -oE 'crc=0x[0-9a-f]+' || true)
HOST_WASM_CRC=$(echo "$HOST_OUT" | grep "^PROBE_PASS WASM_FIB_CRC32 " | grep -oE 'crc32=0x[0-9a-f]+' || true)
echo "  [host] Pinned CRCs: TypedArray=$HOST_TA_CRC Wasm=$HOST_WASM_CRC"

verify_static_arch() {
    local arch="$1"
    local expect_lipo="$arch"
    [ "$arch" = "amd64" ] && expect_lipo="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local jsc_cli="$BUILD_ROOT/jsc-$arch/bin/jsc"
    echo "=== [2/4] Static ABI parity & binary hygiene ($arch) ==="

    local fdir="$sysroot/System/Library/Frameworks/JavaScriptCore.framework"
    local bin="$fdir/Versions/A/JavaScriptCore"
    local sub="$fdir/Versions/A/Libraries/libJavaScriptCore.dylib"

    for f in "$bin" "$sub" "$jsc_cli"; do
        if [ ! -f "$f" ]; then
            fail "[$arch] missing $f"
            return
        fi
        local la
        la=$(lipo -archs "$f")
        if [ "$la" = "$expect_lipo" ]; then
            pass "[$arch] $(basename "$f") lipo -archs == $la"
        else
            fail "[$arch] $(basename "$f") lipo -archs == $la (expected $expect_lipo)"
        fi
        local deps
        deps=$(otool -L "$f" | tail -n +2)
        if echo "$deps" | grep -Eq '(/opt/homebrew|/usr/local/|/Users/)'; then
            fail "[$arch] $(basename "$f") has forbidden host path in otool -L"
            echo "$deps" | sed 's/^/    /'
        else
            pass "[$arch] $(basename "$f") zero forbidden host paths"
        fi
        local icu_cnt
        icu_cnt=$(echo "$deps" | grep -c 'libicu' || true)
        if [ "$icu_cnt" -le 1 ] && ! echo "$deps" | grep -Eq 'libicu(uc|i18n|data)'; then
            pass "[$arch] $(basename "$f") zero duplicate ICU (libicucore count=$icu_cnt)"
        else
            fail "[$arch] $(basename "$f") duplicate/non-sysroot ICU detected"
        fi
    done

    local want_id="/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/JavaScriptCore"
    local got_id
    got_id=$(otool -D "$bin" | tail -n 1)
    if [ "$got_id" = "$want_id" ]; then
        pass "[$arch] JavaScriptCore install_name == $got_id"
    else
        fail "[$arch] JavaScriptCore install_name == $got_id (expected $want_id)"
    fi

    local want_sub="/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Libraries/libJavaScriptCore.dylib"
    local got_sub
    got_sub=$(otool -D "$sub" | tail -n 1)
    if [ "$got_sub" = "$want_sub" ]; then
        pass "[$arch] libJavaScriptCore.dylib install_name == $got_sub"
    else
        fail "[$arch] libJavaScriptCore.dylib install_name == $got_sub (expected $want_sub)"
    fi

    if otool -L "$bin" | grep -q "libJavaScriptCore.dylib.*reexport"; then
        pass "[$arch] JavaScriptCore re-exports libJavaScriptCore.dylib"
    else
        fail "[$arch] JavaScriptCore missing LC_REEXPORT_DYLIB for libJavaScriptCore.dylib"
    fi

    if [ -L "$fdir/Versions/Current" ] && [ -L "$fdir/JavaScriptCore" ] && [ -L "$fdir/Headers" ]; then
        pass "[$arch] JavaScriptCore.framework standard symlinks present"
    else
        fail "[$arch] JavaScriptCore.framework missing standard symlinks"
    fi

    local abi_out
    if abi_out=$(python3 - "$bin" "$sub" "$sysroot" "$HOST_SDK" <<'PY'
import os, subprocess, sys

fw, sub, sysroot, host_sdk = sys.argv[1:5]
tbd_path = os.path.join(host_sdk, "System/Library/Frameworks/JavaScriptCore.framework/JavaScriptCore.tbd")
assert os.path.exists(tbd_path), f"Missing {tbd_path}"
tbd_text = open(tbd_path, encoding="utf-8", errors="ignore").read()

required_c = [
    "_JSCheckScriptSyntax", "_JSEvaluateScript", "_JSGarbageCollect",
    "_JSContextGroupCreate", "_JSContextGroupRetain", "_JSContextGroupRelease",
    "_JSGlobalContextCreate", "_JSGlobalContextCreateInGroup", "_JSGlobalContextRetain",
    "_JSGlobalContextRelease", "_JSContextGetGlobalObject", "_JSContextGetGroup",
    "_JSContextGetGlobalContext", "_JSGlobalContextCopyName", "_JSGlobalContextSetName",
    "_JSValueGetType", "_JSValueIsUndefined", "_JSValueIsNull", "_JSValueIsBoolean",
    "_JSValueIsNumber", "_JSValueIsString", "_JSValueIsSymbol", "_JSValueIsObject",
    "_JSValueIsArray", "_JSValueIsDate", "_JSValueIsBigInt",
    "_JSValueIsObjectOfClass", "_JSValueIsEqual", "_JSValueIsStrictEqual",
    "_JSValueIsInstanceOfConstructor", "_JSValueMakeUndefined", "_JSValueMakeNull",
    "_JSValueMakeBoolean", "_JSValueMakeNumber", "_JSValueMakeString",
    "_JSValueMakeSymbol", "_JSValueMakeFromJSONString", "_JSValueCreateJSONString",
    "_JSValueToBoolean", "_JSValueToNumber", "_JSValueToInt32", "_JSValueToUInt32",
    "_JSValueToInt64", "_JSValueToUInt64", "_JSValueToStringCopy", "_JSValueToObject",
    "_JSValueProtect", "_JSValueUnprotect",
    "_JSBigIntCreateWithDouble", "_JSBigIntCreateWithInt64",
    "_JSBigIntCreateWithUInt64", "_JSBigIntCreateWithString",
    "_JSClassCreate", "_JSClassRetain", "_JSClassRelease",
    "_JSObjectMake", "_JSObjectMakeFunctionWithCallback", "_JSObjectMakeConstructor",
    "_JSObjectMakeArray", "_JSObjectMakeDate", "_JSObjectMakeError", "_JSObjectMakeRegExp",
    "_JSObjectMakeDeferredPromise", "_JSObjectMakeFunction",
    "_JSObjectGetPrototype", "_JSObjectSetPrototype", "_JSObjectHasProperty",
    "_JSObjectGetProperty", "_JSObjectSetProperty", "_JSObjectDeleteProperty",
    "_JSObjectGetPropertyAtIndex", "_JSObjectSetPropertyAtIndex",
    "_JSObjectGetPrivate", "_JSObjectSetPrivate", "_JSObjectIsFunction",
    "_JSObjectCallAsFunction", "_JSObjectIsConstructor", "_JSObjectCallAsConstructor",
    "_JSObjectCopyPropertyNames", "_JSPropertyNameArrayRetain",
    "_JSPropertyNameArrayRelease", "_JSPropertyNameArrayGetCount",
    "_JSPropertyNameArrayGetNameAtIndex",
    "_JSStringCreateWithCharacters", "_JSStringCreateWithUTF8CString",
    "_JSStringRetain", "_JSStringRelease", "_JSStringGetLength",
    "_JSStringGetCharactersPtr", "_JSStringGetMaximumUTF8CStringSize",
    "_JSStringGetUTF8CString", "_JSStringIsEqual", "_JSStringIsEqualToUTF8CString",
    "_JSStringCreateWithCFString", "_JSStringCopyCFString",
    "_JSValueGetTypedArrayType", "_JSObjectMakeTypedArray",
    "_JSObjectMakeTypedArrayWithBytesNoCopy", "_JSObjectMakeTypedArrayWithArrayBuffer",
    "_JSObjectMakeTypedArrayWithArrayBufferAndOffset", "_JSObjectGetTypedArrayBytesPtr",
    "_JSObjectGetTypedArrayLength", "_JSObjectGetTypedArrayByteLength",
    "_JSObjectGetTypedArrayByteOffset", "_JSObjectGetTypedArrayBuffer",
    "_JSObjectMakeArrayBufferWithBytesNoCopy", "_JSObjectGetArrayBufferBytesPtr",
    "_JSObjectGetArrayBufferByteLength",
]
required_objc = [
    "_OBJC_CLASS_$_JSContext",
    "_OBJC_CLASS_$_JSValue",
    "_OBJC_CLASS_$_JSVirtualMachine",
    "_OBJC_CLASS_$_JSManagedValue",
]

exports = set()
for p in (fw, sub):
    out = subprocess.check_output(["nm", "-gU", p], text=True)
    for ln in out.splitlines():
        parts = ln.split()
        if parts:
            exports.add(parts[-1])

miss_c = [s for s in required_c if s not in exports]
miss_o = [s for s in required_objc if s not in exports]
tbd_matched = sum(1 for s in required_c if s in tbd_text and s in exports)
total_c = sum(1 for s in exports if s.startswith("_JS") and not s.startswith("_JSPropertyDescriptor"))

# Check WebKit.framework JSC symbols
wk = os.path.join(sysroot, "System/Library/Frameworks/WebKit.framework/Versions/A/WebKit")
wk_miss = []
wk_checked = 0
if os.path.exists(wk):
    wk_undef = subprocess.check_output(["nm", "-u", wk], text=True).splitlines()
    for s in wk_undef:
        s = s.strip()
        if any(k in s for k in ("_JS", "JSContext", "JSValue", "JSVirtualMachine", "JSManagedValue")) and "NSJSON" not in s:
            wk_checked += 1
            if s not in exports:
                wk_miss.append(s)

print(f"c_exports={total_c} required_c={len(required_c)-len(miss_c)}/{len(required_c)} tbd_matched={tbd_matched} objc={len(required_objc)-len(miss_o)}/{len(required_objc)} webkit_jsc={wk_checked-len(wk_miss)}/{wk_checked}")
if miss_c or miss_o or wk_miss:
    if miss_c: print("MISS_C:", miss_c)
    if miss_o: print("MISS_OBJC:", miss_o)
    if wk_miss: print("MISS_WEBKIT:", wk_miss)
    sys.exit(1)
PY
    ); then
        pass "[$arch] Static ABI parity ($abi_out)"
    else
        fail "[$arch] Static ABI parity failed: $abi_out"
    fi
}

build_guest_probe() {
    local arch="$1"
    local clang_arch="$arch"
    local extra_flags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        extra_flags="-mno-avx -mno-avx2"
    fi
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local out_bin="$WORK/probe-$arch"

    clang -arch "$clang_arch" $extra_flags -fobjc-arc -O2 -fno-autolink \
        -mmacosx-version-min=11.0 -Wno-deprecated-declarations \
        -Wno-nullability-completeness -Wno-missing-method-return-type \
        -Wno-ignored-pragmas -Wno-unguarded-availability-new \
        -isysroot "$HOST_SDK" \
        -Wl,-syslibroot,"$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -framework Foundation -framework CoreFoundation -framework JavaScriptCore \
        -lobjc -lSystem \
        "$PROBE_SRC" -o "$out_bin"
    echo "$out_bin"
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmds="$3" timeout_s="$4" done_marker="$5"
    shift 5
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
            prev = cmds[cmd_idx - 1]
            # Wait for long-running commands to print their marker on its own line (ignore echoed command)
            if "P8-WEB-1-jsc-probe" in prev and not re.search(r"^P8_WEB_1_JSC_PROBE_DONE ", txt, re.M):
                if (time.time() - last_send) < 120.0:
                    continue
            if "JSC_CLI_JIT_ON" in prev and not re.search(r"^JSC_CLI_JIT_ON_END$", txt, re.M):
                if (time.time() - last_send) < 120.0:
                    continue
            if "JSC_CLI_JIT_OFF" in prev and not re.search(r"^JSC_CLI_JIT_OFF_END$", txt, re.M):
                if (time.time() - last_send) < 180.0:
                    continue
            tail = txt[-120:]
            if (time.time() - last_send) >= 2.0 and (re.search(r"[#$]\s*$", tail) or (time.time() - last_send) >= 15.0):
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

check_guest_log() {
    local arch="$1" clean_log="$2" min_speedup="$3"

    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] Kernel panic detected"
    else
        pass "[$arch] Zero kernel panics"
    fi

    if grep -Eq "Illegal instruction|Segmentation fault|Bus error|Trace/BPT trap" "$clean_log"; then
        fail "[$arch] Crash signal (SIGILL/SIGSEGV/SIGBUS) detected"
    else
        pass "[$arch] Zero SIGILL/SIGSEGV/SIGBUS crashes"
    fi

    if grep -q "^CRASH_CORPSES=0$" "$clean_log"; then
        pass "[$arch] Zero ReportCrash corpses"
    else
        fail "[$arch] ReportCrash corpses check failed"
    fi

    for tok in C_ES2024_FEATURES OBJC_BRIDGE_AND_EXPORT WASM_FIB_CRC32 JIT_HOT_LOOP; do
        if grep -q "^PROBE_PASS $tok " "$clean_log"; then
            pass "[$arch] $tok"
        else
            fail "[$arch] $tok"
        fi
    done

    if [ -n "$HOST_TA_CRC" ] && grep -q "^PROBE_PASS C_ES2024_FEATURES .*$HOST_TA_CRC" "$clean_log"; then
        pass "[$arch] TypedArray CRC matches host ($HOST_TA_CRC)"
    else
        fail "[$arch] TypedArray CRC mismatch vs host ($HOST_TA_CRC)"
    fi

    if [ -n "$HOST_WASM_CRC" ] && grep -q "^PROBE_PASS WASM_FIB_CRC32 .*$HOST_WASM_CRC" "$clean_log"; then
        pass "[$arch] WebAssembly CRC32 matches host ($HOST_WASM_CRC)"
    else
        fail "[$arch] WebAssembly CRC32 mismatch vs host ($HOST_WASM_CRC)"
    fi

    if grep -q "^P8_WEB_1_JSC_PROBE_DONE fails=0$" "$clean_log"; then
        pass "[$arch] guest probe overall fails=0"
    else
        fail "[$arch] guest probe overall fails != 0"
    fi

    # Verify jsc CLI JIT ON vs JIT OFF speedup and hash fidelity
    local jit_eval
    if jit_eval=$(python3 - "$clean_log" "$min_speedup" <<'PY'
import re, sys
txt = open(sys.argv[1], encoding="utf-8").read()
min_spd = float(sys.argv[2])
m_on  = re.search(r"^JSC_BENCH_ON hash=(0x[0-9a-f]+) ms=([0-9.]+)", txt, re.M)
m_off = re.search(r"^JSC_BENCH_OFF hash=(0x[0-9a-f]+) ms=([0-9.]+)", txt, re.M)
if not m_on or not m_off:
    print("missing JSC_BENCH_ON or JSC_BENCH_OFF lines")
    sys.exit(1)
h_on, ms_on = m_on.group(1), float(m_on.group(2))
h_off, ms_off = m_off.group(1), float(m_off.group(2))
if h_on != h_off:
    print(f"hash mismatch: JIT_ON={h_on} vs JIT_OFF={h_off}")
    sys.exit(1)
speedup = ms_off / max(ms_on, 0.001)
print(f"hash={h_on} jit_on={ms_on:.2f}ms jit_off={ms_off:.2f}ms speedup={speedup:.2f}x (min={min_spd:.1f}x)")
if speedup < min_spd:
    sys.exit(1)
PY
    ); then
        pass "[$arch] jsc CLI JIT tier-up proof ($jit_eval)"
    else
        fail "[$arch] jsc CLI JIT tier-up proof failed ($jit_eval)"
    fi
}

write_jsc_bench_script() {
    local dst="$1" iters="$2" warmup="$3"
    cat > "$dst" <<EOF
function hot(n) {
    let a = 0x12345678 | 0;
    let b = 0x9abcdef1 | 0;
    let c = 0x0fedcba9 | 0;
    for (let i = 1; i <= n; i++) {
        a = (a + b + (i ^ 0x5a5a5a5a)) | 0;
        b = ((b << 5) - b + (a >>> 3) + c) | 0;
        c = (c ^ ((a + i) | 0)) | 0;
    }
    return ((a ^ b ^ c) >>> 0);
}
hot(${warmup});
const t0 = Date.now();
const r = hot(${iters});
const dt = Date.now() - t0;
const tag = (typeof arguments !== "undefined" && arguments.length > 0) ? arguments[0] : "JSC_BENCH";
print(tag + " hash=0x" + r.toString(16).padStart(8, "0") + " ms=" + dt.toFixed(2));
EOF
}

run_guest_arm64() {
    echo "=== [3/4] Live arm64 cold-boot guest verification (qemu-system-aarch64 HVF) ==="
    local sysroot="$BUILD_ROOT/sysroot-arm64"
    local base="$BUILD_ROOT/sysroot-arm64-good"
    [ -d "$base" ] || base="$sysroot"
    local probe_bin
    probe_bin=$(build_guest_probe arm64)

    local clone="$WORK/sysroot-arm64-clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"
    rm -rf "$clone/System/Library/Frameworks/JavaScriptCore.framework"
    cp -R "$sysroot/System/Library/Frameworks/JavaScriptCore.framework" "$clone/System/Library/Frameworks/JavaScriptCore.framework"
    mkdir -p "$clone/usr/local/bin" "$clone/usr/local/share"
    cp -f "$probe_bin" "$clone/usr/local/bin/P8-WEB-1-jsc-probe"
    cp -f "$BUILD_ROOT/jsc-arm64/bin/jsc" "$clone/usr/local/bin/jsc"
    chmod 755 "$clone/usr/local/bin/P8-WEB-1-jsc-probe" "$clone/usr/local/bin/jsc"
    write_jsc_bench_script "$clone/usr/local/share/jsc-bench.js" 50000000 200000
    cat > "$clone/usr/local/bin/p8w1.sh" <<'EOF'
#!/bin/sh
uname -a
/usr/local/bin/P8-WEB-1-jsc-probe --iters=10000000
/usr/local/bin/jsc /usr/local/share/jsc-bench.js -- JSC_BENCH_ON
/usr/local/bin/jsc --useJIT=false /usr/local/share/jsc-bench.js -- JSC_BENCH_OFF
n=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=${n:-0}"
echo "P8_WEB_1_ARM64_GATE_DONE"
EOF
    chmod 755 "$clone/usr/local/bin/p8w1.sh"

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
/usr/local/bin/p8w1.sh
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "P8_WEB_1_ARM64_GATE_DONE" \
        "$qemu" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 1 \
        -bios "$fw" \
        -drive "if=none,id=esp,format=raw,file=$esp" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device \
        -display none -monitor none -no-reboot -no-shutdown \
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

    grep -E "^(PROBE_|P8_WEB_1_|JSC_BENCH_|CRASH_CORPSES=|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Illegal|Segmentation|Bus error)" "$clean_log" | head -n 60 | sed 's/^/  [arm64-guest] /' || true
    check_guest_log arm64 "$clean_log" "10.0"
}

run_guest_amd64() {
    echo "=== [4/4] Live amd64 cold-boot guest verification (qemu-system-x86_64 TCG) ==="
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    local sysroot="$BUILD_ROOT/sysroot-amd64"
    local probe_bin
    probe_bin=$(build_guest_probe amd64)

    local clone="$WORK/sysroot-amd64-clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    mkdir -p "$clone/usr/local/bin" "$clone/usr/local/share"
    cp -f "$probe_bin" "$clone/usr/local/bin/P8-WEB-1-jsc-probe"
    cp -f "$BUILD_ROOT/jsc-amd64/bin/jsc" "$clone/usr/local/bin/jsc"
    chmod 755 "$clone/usr/local/bin/P8-WEB-1-jsc-probe" "$clone/usr/local/bin/jsc"
    write_jsc_bench_script "$clone/usr/local/share/jsc-bench.js" 2000000 50000
    cat > "$clone/usr/local/bin/p8w1.sh" <<'EOF'
#!/bin/sh
uname -a
/usr/local/bin/P8-WEB-1-jsc-probe --iters=1000000
/usr/local/bin/jsc /usr/local/share/jsc-bench.js -- JSC_BENCH_ON
/usr/local/bin/jsc --useJIT=false /usr/local/share/jsc-bench.js -- JSC_BENCH_OFF
n=$(ls /Library/Logs/DiagnosticReports/*.crash /Library/Logs/DiagnosticReports/*.ips 2>/dev/null | wc -l | tr -d ' ')
echo "CRASH_CORPSES=${n:-0}"
echo "P8_WEB_1_AMD64_GATE_DONE"
EOF
    chmod 755 "$clone/usr/local/bin/p8w1.sh"

    local img_base="$WORK/eden-amd64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [amd64] Building temp x86_64 image..."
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
/usr/local/bin/p8w1.sh
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-420}" "P8_WEB_1_AMD64_GATE_DONE" \
        "$qemu" -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$esp,format=raw,file.locking=off" \
        -drive "file=$hfs,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$fw" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true

    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi

    local clean_log="$WORK/amd64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(PROBE_|P8_WEB_1_|JSC_BENCH_|CRASH_CORPSES=|Darwin |dyld:|Library not loaded:|  Reason:|  tried:|Illegal|Segmentation|Bus error)" "$clean_log" | head -n 60 | sed 's/^/  [amd64-guest] /' || true
    check_guest_log amd64 "$clean_log" "1.5"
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

echo "=== P8-WEB-1-jsc-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
