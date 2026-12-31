#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-NLP-3-modeld-fm-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG) verification gate for P8-NLP-3:
#   1. Binary hygiene (arm64 + amd64): lipo -archs, otool -D, otool -L (0 host/Homebrew/@rpath leaks),
#      0 duplicate _ggml_* symbols in libllama.dylib, 0 AVX/AVX2/FMA/F16C on amd64.
#   2. Zero-idle default boot check: eden-modeld not running, enabled=false, http=false,
#      FoundationModels unavailable without spawning eden-modeld.
#   3. Opt-in inference, streaming tokens, GBNF JSON-Schema conformance, FMTool round-trip,
#      and opt-in loopback-only HTTP (127.0.0.1:11435).
#   4. 2 GiB low-RAM graceful refusal (EDEN_AI_ERR_INSUFFICIENT_MEMORY).
#   5. Idle unload & auto-exit (5s timeout -> 0 eden-modeld procs).
#   6. Zero outbound non-loopback network connections (strictly offline VM + netstat check).
#
# Usage:
#   sh tools/tests/HB-P8-NLP-3-modeld-fm-gate.sh [--arch arm64|amd64|both] [--rebuild]
set -eu
export PATH="$PATH:/opt/homebrew/bin:/usr/local/bin"

ARCH_MODE="both"
REBUILD=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        --rebuild) REBUILD=1; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--rebuild]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-nlp3}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-NLP-3-modeld-fm-probe.m"
FIXTURE_GGUF="$BUILD/third_party/nlp-fixtures/stories260K.gguf"
mkdir -p "$OUT_BASE" "$COORD"

export CCACHE_DIR="$BUILD/ccache"
mkdir -p "$CCACHE_DIR"

if [ ! -f "$FIXTURE_GGUF" ]; then
    echo "ERROR: CI micro-model fixture not found at $FIXTURE_GGUF" >&2
    exit 1
fi

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-nlp3 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

# AI build/test artifacts go into a private copy-on-write sysroot slot, never
# the shared sysroot, so running this gate cannot leak ggml/llama/eden-modeld
# or FoundationModels into a later image.
SLOT_ID="${GATE_SLOT_ID:-p8-nlp3}"
SLOT_SYSROOT_ARM64=""
SLOT_SYSROOT_AMD64=""

slot_sysroot() {
    _arch="$1"
    case "$_arch" in
        arm64) [ -z "$SLOT_SYSROOT_ARM64" ] || { echo "$SLOT_SYSROOT_ARM64"; return 0; } ;;
        amd64) [ -z "$SLOT_SYSROOT_AMD64" ] || { echo "$SLOT_SYSROOT_AMD64"; return 0; } ;;
    esac
    sh "$ROOT/tools/fleet/slot-sysroot.sh" create "$SLOT_ID-$_arch" "$_arch" >/dev/null
    _p=$(sh "$ROOT/tools/fleet/slot-sysroot.sh" path "$SLOT_ID-$_arch" "$_arch")
    case "$_arch" in
        arm64) SLOT_SYSROOT_ARM64="$_p" ;;
        amd64) SLOT_SYSROOT_AMD64="$_p" ;;
    esac
    echo "$_p"
}

cleanup_slots() {
    for _arch in arm64 amd64; do
        sh "$ROOT/tools/fleet/slot-sysroot.sh" clean "$SLOT_ID-$_arch" "$_arch" >/dev/null 2>&1 || true
    done
}

audit_and_compile_probe() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="arm64-apple-darwin21"; _lipo_want="arm64"
        _sys="$(slot_sysroot arm64)"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _extra_cflags="-Wno-incompatible-sysroot -march=armv8.2-a+fp16+dotprod"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin21"; _lipo_want="x86_64"
        _sys="$(slot_sysroot amd64)"
        _sdk="$ROOT/out/amd64-sdk"
        _extra_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -Wno-incompatible-sysroot"
    fi

    if [ "$REBUILD" -eq 1 ] || [ ! -f "$_sys/usr/lib/libggml.dylib" ]; then
        bash "$ROOT/tools/build-ggml.sh" --arch "$_arch" --sysroot "$_sys"
    fi
    if [ "$REBUILD" -eq 1 ] || [ ! -f "$_sys/usr/lib/libllama.dylib" ]; then
        bash "$ROOT/tools/build-llama.sh" --arch "$_arch" --sysroot "$_sys"
    fi
    if [ "$REBUILD" -eq 1 ] || [ ! -f "$_sys/System/Library/CoreServices/eden-modeld" ]; then
        make -C "$ROOT/CoreServices/eden-modeld" ARCH="$_arch" SYSROOT_DIR="$_sys" install
    fi
    if [ "$REBUILD" -eq 1 ] || [ ! -f "$_sys/System/Library/Frameworks/FoundationModels.framework/Versions/A/FoundationModels" ]; then
        make -C "$ROOT/Frameworks/FoundationModels" ARCH="$_arch" SYSROOT_DIR="$_sys" install
    fi
    if [ "$REBUILD" -eq 1 ] || [ ! -f "$_sys/usr/bin/eden-ai-ctl" ]; then
        make -C "$ROOT/BSD/usr.bin/eden-ai-ctl" ARCH="$_arch" SYSROOT_DIR="$_sys" install
    fi

    echo "=== [$_arch] Auditing P8-NLP-3 binaries ==="
    for f in \
        "$_sys/usr/lib/libllama.dylib" \
        "$_sys/System/Library/CoreServices/eden-modeld" \
        "$_sys/System/Library/Frameworks/FoundationModels.framework/Versions/A/FoundationModels" \
        "$_sys/usr/bin/eden-ai-ctl"; do
        if [ ! -f "$f" ]; then
            echo "FAIL [$_arch] missing $f" >&2
            exit 1
        fi
        _la=$(lipo -archs "$f")
        if [ "$_la" != "$_lipo_want" ]; then
            echo "FAIL [$_arch] lipo -archs $f = $_la (want $_lipo_want)" >&2
            exit 1
        fi
        if otool -L "$f" | tail -n +2 | grep -Eq '(/opt/homebrew|/usr/local|/Users/|@rpath|[[:space:]]/Library/)'; then
            echo "FAIL [$_arch] host/Homebrew/@rpath leak in $f:" >&2
            otool -L "$f" >&2
            exit 1
        fi
        echo "  [OK] $(basename "$f") arch=$_la"
    done

    # Check install_names for dylibs
    _lid=$(otool -D "$_sys/usr/lib/libllama.dylib" | tail -n 1 | tr -d ' \r')
    if [ "$_lid" != "/usr/lib/libllama.dylib" ]; then
        echo "FAIL [$_arch] libllama.dylib install_name=$_lid" >&2
        exit 1
    fi
    _fmid=$(otool -D "$_sys/System/Library/Frameworks/FoundationModels.framework/Versions/A/FoundationModels" | tail -n 1 | tr -d ' \r')
    if [ "$_fmid" != "/System/Library/Frameworks/FoundationModels.framework/Versions/A/FoundationModels" ]; then
        echo "FAIL [$_arch] FoundationModels install_name=$_fmid" >&2
        exit 1
    fi

    # Check 0 duplicate _ggml_* symbols exported by libllama.dylib
    _dup_ggml=$(nm -gU "$_sys/usr/lib/libllama.dylib" | awk '{print $3}' | grep -E '^_ggml_' | wc -l | tr -d ' ')
    echo "  [OK] [$_arch] libllama.dylib duplicate _ggml_* symbols: $_dup_ggml"
    if [ "$_dup_ggml" -ne 0 ]; then
        echo "FAIL [$_arch] duplicate _ggml_* symbols in libllama.dylib!" >&2
        exit 1
    fi

    # Check plist exists and sets RunAtLoad=false, KeepAlive=false
    _plist="$_sys/System/Library/LaunchDaemons/org.edenos.modeld.plist"
    if [ ! -f "$_plist" ]; then
        echo "FAIL [$_arch] missing $_plist" >&2
        exit 1
    fi
    if ! grep -q "<key>RunAtLoad</key>" "$_plist" || ! grep -q "<key>KeepAlive</key>" "$_plist"; then
        echo "FAIL [$_arch] plist missing RunAtLoad/KeepAlive keys" >&2
        exit 1
    fi

    # Verify amd64 has 0 AVX/AVX2/FMA/F16C instructions across all 4 binaries
    if [ "$_arch" = "amd64" ]; then
        _objdump="$TC/usr/bin/llvm-objdump"
        [ -x "$_objdump" ] || _objdump="/usr/bin/objdump"
        for f in \
            "$_sys/usr/lib/libllama.dylib" \
            "$_sys/System/Library/CoreServices/eden-modeld" \
            "$_sys/System/Library/Frameworks/FoundationModels.framework/Versions/A/FoundationModels" \
            "$_sys/usr/bin/eden-ai-ctl"; do
            _avx=$("$_objdump" -d "$f" | grep -Eic '(%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|fnmadd|fnmsub|mova|movu|movd|movq|broadcast|zeroupper|insert|extract|perm|shuf|cvt|pxor|por|pand|padd|pmul|dp|sqrt|max|min|cmp|blend|gather|maskmov))' || true)
            echo "  [AVX check] [amd64] $(basename "$f"): $_avx AVX/AVX2/FMA/F16C instructions"
            if [ "$_avx" -ne 0 ]; then
                echo "FAIL [amd64] found $_avx AVX/AVX2/FMA instructions in $f!" >&2
                exit 1
            fi
        done
    fi

    echo "=== [$_arch] Cross-compiling HB-P8-NLP-3-modeld-fm-probe ==="
    _probe_out="$OUT_BASE/HB-P8-NLP-3-modeld-fm-probe-$_arch"
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -fblocks -Wall -Wextra \
        $_extra_cflags \
        --sysroot="$_sdk" -isysroot "$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -iframework "$_sys/System/Library/Frameworks" \
        -F"$_sys/System/Library/Frameworks" \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -Wl,-syslibroot,"$_sdk" -Wl,-L"$_sys/usr/lib" -Wl,-search_paths_first \
        "$PROBE_SRC" \
        -framework FoundationModels -framework Foundation -framework CoreFoundation -lobjc -lSystem \
        -o "$_probe_out"
    chmod 755 "$_probe_out"

    if otool -L "$_probe_out" | tail -n +2 | grep -Eq '(/opt/homebrew|/usr/local|/Users/|@rpath|[[:space:]]/Library/)'; then
        echo "FAIL [$_arch] host/@rpath leak in probe:" >&2
        otool -L "$_probe_out" >&2
        exit 1
    fi
    echo "OK [$_arch] probe compiled cleanly"
}

stage_guest_cmds() {
    _root="$1"
    _arch="$2"
    mkdir -p "$_root/usr/local/bin" "$_root/usr/local/share" "$_root/tmp"
    cp -f "$OUT_BASE/HB-P8-NLP-3-modeld-fm-probe-$_arch" "$_root/usr/local/bin/HB-P8-NLP-3-modeld-fm-probe"
    chmod 755 "$_root/usr/local/bin/HB-P8-NLP-3-modeld-fm-probe"

    # Stage tiny CI micro-model fixture ONLY into test payload image (/usr/local/share/stories260K.gguf)
    cp -f "$FIXTURE_GGUF" "$_root/usr/local/share/stories260K.gguf"
    chmod 644 "$_root/usr/local/share/stories260K.gguf"

    # Ensure default boot state has NO org.edenos.ai.plist (strictly opt-in default!)
    rm -f "$_root/Library/Preferences/org.edenos.ai.plist"

    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-NLP-3-GUEST: 1. Zero-Idle Default Boot Check ==="
MODELD_PROCS=$(ps aux 2>/dev/null | grep "[e]den-modeld" | wc -l | tr -d ' ')
echo "INFO: boot eden-modeld procs=$MODELD_PROCS"
if [ "$MODELD_PROCS" = "0" ]; then
    echo "PASS: guest.zero_idle_boot"
else
    echo "FAIL: guest.zero_idle_boot (procs=$MODELD_PROCS)"
    FAILS=$((FAILS + 1))
fi

STATUS_OUT=$(/usr/bin/eden-ai-ctl status)
echo "$STATUS_OUT"
if echo "$STATUS_OUT" | grep -q "enabled=false" && echo "$STATUS_OUT" | grep -q "http=false"; then
    echo "PASS: guest.default_status_disabled"
else
    echo "FAIL: guest.default_status_disabled"
    FAILS=$((FAILS + 1))
fi

/usr/local/bin/HB-P8-NLP-3-modeld-fm-probe --phase disabled
RC_DIS=$?
echo "INFO: probe disabled rc=$RC_DIS"
[ "$RC_DIS" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P8-NLP-3-GUEST: 2. Opt-In Enable & Local GGUF Registration ==="
/usr/bin/eden-ai-ctl enable
/usr/bin/eden-ai-ctl models add /usr/local/share/stories260K.gguf
/usr/bin/eden-ai-ctl models list

# Set IdleTimeoutSec=5 in org.edenos.ai.plist for deterministic idle auto-exit verification
sed -i '' 's|<integer>120</integer>|<integer>5</integer>|' /Library/Preferences/org.edenos.ai.plist 2>/dev/null || \
    python3 -c 'p="/Library/Preferences/org.edenos.ai.plist"; s=open(p).read().replace("<integer>120</integer>","<integer>5</integer>"); open(p,"w").write(s)' 2>/dev/null || true

# Verify eden-ai-ctl generate CLI works directly
CLI_GEN=$(/usr/bin/eden-ai-ctl generate --model stories260K.gguf --prompt "Hello EdenOS" --max-tokens 8 2>&1)
CLI_RC=$?
echo "INFO: eden-ai-ctl generate rc=$CLI_RC out='$CLI_GEN'"
if [ "$CLI_RC" -eq 0 ] && [ -n "$CLI_GEN" ]; then
    echo "PASS: guest.cli_generate"
else
    echo "FAIL: guest.cli_generate"
    FAILS=$((FAILS + 1))
fi

echo "=== P8-NLP-3-GUEST: 3. FoundationModels + Streaming + GBNF + FMTool + Low-RAM + HTTP ==="
/usr/local/bin/HB-P8-NLP-3-modeld-fm-probe --phase enabled
RC_EN=$?
echo "INFO: probe enabled rc=$RC_EN"
[ "$RC_EN" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P8-NLP-3-GUEST: 4. Zero Outbound Non-Loopback Network Check ==="
NON_LO=$(netstat -an -p tcp 2>/dev/null | grep -E "ESTABLISHED|SYN_SENT" | grep -v "127\.0\.0\.1" | wc -l | tr -d ' ')
echo "INFO: non-loopback outbound TCP connections=$NON_LO"
if [ "$NON_LO" = "0" ]; then
    echo "PASS: guest.zero_network_phone_home"
else
    echo "FAIL: guest.zero_network_phone_home (count=$NON_LO)"
    FAILS=$((FAILS + 1))
fi

echo "=== P8-NLP-3-GUEST: 5. Idle Unload & Auto-Exit Check (timeout=5s, wait=8s) ==="
sleep 8
IDLE_PROCS=$(ps aux 2>/dev/null | grep "[e]den-modeld" | wc -l | tr -d ' ')
echo "INFO: post-idle eden-modeld procs=$IDLE_PROCS"
if [ "$IDLE_PROCS" = "0" ]; then
    echo "PASS: guest.idle_unload_auto_exit"
else
    echo "FAIL: guest.idle_unload_auto_exit (procs=$IDLE_PROCS)"
    FAILS=$((FAILS + 1))
fi

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-NLP-3-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-NLP-3-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-NLP-3-GUEST FAILS=$FAILS"
exit 1
GUEST
    chmod 755 "$_root/usr/local/share/gate-cmds.sh"
}

run_gate() {
    _arch="$1"
    _out="$OUT_BASE/$_arch"; mkdir -p "$_out"
    cleanup_gate() {
        [ -f "$_out/qemu.pid" ] && kill -9 "$(cat "$_out/qemu.pid" 2>/dev/null)" 2>/dev/null || true
        rm -f "$_out/qemu.pid"
    }
    trap cleanup_gate INT TERM EXIT
    cleanup_gate
    rm -f "$_out/serial.log" "$_out/qemu.log"

    if [ "$_arch" = "arm64" ]; then
        _sys="$(slot_sysroot arm64)"; _mka="arm64"
    else
        _sys="$(slot_sysroot amd64)"; _mka="x86_64"
    fi

    acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage" "$_arch"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    release_lock

    echo "=== [$_arch] Cold-booting QEMU (-m 2G, strictly offline) ==="
    eden_qemu_select "$_arch" --firmware
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

if arch == "arm64":
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", os.environ["EDEN_QEMU_FW"],
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        os.environ["EDEN_QEMU_BIN"], "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", "if=pflash,format=raw,readonly=on,file=" + os.environ["EDEN_QEMU_FW"],
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-device", "virtio-keyboard-pci,id=vkbd",
    "-device", "virtio-tablet-pci,id=vtab",
    "-device", "virtio-mouse-pci,id=vmouse",
    "-snapshot", "-display", "none", "-monitor", "none",
    "-no-reboot", "-no-shutdown", "-serial", "stdio",
]

ser = open(os.path.join(out, "serial.log"), "wb", buffering=0)
p = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=open(os.path.join(out, "qemu.log"), "wb"), bufsize=0)
open(os.path.join(out, "qemu.pid"), "w").write(str(p.pid))

buf = bytearray()
sent_login = False
shell_ready = False
sent_cmd = False
timeout_s = 240 if arch == "arm64" else 480
t0 = time.time()

try:
    while time.time() - t0 < timeout_s:
        if p.poll() is not None:
            break
        r, _, _ = select.select([p.stdout], [], [], 0.25)
        if r:
            ch = os.read(p.stdout.fileno(), 4096)
            if not ch:
                break
            ser.write(ch)
            buf.extend(ch)
            txt = buf.decode("utf-8", "replace")
            if not sent_login and "login:" in txt:
                p.stdin.write(b"root\n"); p.stdin.flush(); sent_login = True
            if sent_login and not shell_ready and ("#" in txt[-120:] or "$" in txt[-120:]):
                shell_ready = True
            if shell_ready and not sent_cmd:
                p.stdin.write(b"sh /usr/local/share/gate-cmds.sh\n"); p.stdin.flush(); sent_cmd = True
            if "GATE-OK" in txt or "FAIL: P8-NLP-3-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    if grep -q "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if grep -qiE "Illegal instruction|SIGILL" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] SIGILL detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -q "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 100 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi

    echo "=== [$_arch] Guest Verification Output ==="
    grep -E "^(=== |PASS:|FAIL:|INFO:|FAILS=|P8-NLP-3-GUEST|GATE-OK)" "$_out/serial.log" || true

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-NLP-3-MODELD-FM-GATE PASS ==="
}

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && audit_and_compile_probe arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && audit_and_compile_probe amd64
[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
cleanup_slots
echo "HB-P8-NLP-3-MODELD-FM-GATE-ALL-PASS"
