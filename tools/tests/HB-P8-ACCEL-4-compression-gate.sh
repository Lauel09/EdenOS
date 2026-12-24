#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P8-ACCEL-4-compression-gate.sh -- Dual-arch (arm64 HVF + amd64 TCG)
# verification gate for P8-ACCEL-4:
#   - /usr/lib/libcompression.dylib hardening (dedup contrib/lzfse, google/brotli MIT,
#     strict export table hygiene, truncation contract, bounded chunked streaming,
#     compression_stream_init_with_state_buffer)
#   - /usr/include/compression.modulemap installed on both sysroots
#   - Foundation.framework NSData / NSMutableData compression APIs (-lcompression)
#   - Bidirectional host <-> EdenOS bit-exact SHA-256 cross-decode across all 6 algorithms
#     (LZFSE, LZ4, LZ4_RAW, ZLIB, LZMA, BROTLI) x 2 modes (buffer + 257B streaming) + 4 NSData
#   - Unmodified host-compiled macOS Mach-O probe binary running in both arm64 & amd64 guests
#
# Usage:
#   sh tools/tests/HB-P8-ACCEL-4-compression-gate.sh [--arch arm64|amd64|both]
set -eu
for _p in /opt/homebrew/bin /usr/local/bin; do
    [ -d "$_p" ] && case ":$PATH:" in *":$_p:"*) ;; *) PATH="$PATH:$_p" ;; esac
done
export PATH

ARCH_MODE="both"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
LOCK="$COORD/buildlock"
OUT_BASE="${GATE_OUT:-/tmp/HB-P8-accel4}"
PROBE_SRC="$ROOT/tools/tests/HB-P8-ACCEL-4-compression-probe.m"
HOST_REF="$ROOT/tools/tests/HB-P8-ACCEL-4-host-ref.txt"
HOST_FIXTURES="$OUT_BASE/host-fixtures"
mkdir -p "$OUT_BASE" "$COORD" "$HOST_FIXTURES"

acquire_lock() {
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$LOCK"; continue; }
        sleep 2
    done
    printf 'HB-P8-accel4 %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    trap 'rm -rf "$LOCK"' EXIT
}
release_lock() { rm -rf "$LOCK"; trap - EXIT; }

echo "=== [host] Compiling & running macOS reference probe + generating host fixtures ==="
/usr/bin/clang -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -framework Foundation -lcompression "$PROBE_SRC" -o "$OUT_BASE/host-probe"

_host_ref_tmp="$OUT_BASE/host-ref.txt"
{
    echo "# Host macOS /usr/lib/libcompression.dylib + Foundation NSData reference output"
    echo "# Host: $(uname -srm) / $(sw_vers -productName) $(sw_vers -productVersion)"
    echo ""
    "$OUT_BASE/host-probe" --host --self-test --generate-fixtures "$HOST_FIXTURES"
} | tee "$_host_ref_tmp"

if ! grep -q "SUMMARY HB-P8-ACCEL-4-compression-probe FAILS=0" "$_host_ref_tmp"; then
    echo "FAIL [host] reference probe failed" >&2
    exit 1
fi
if [ "${UPDATE_HOST_REF:-0}" = "1" ] || [ ! -f "$HOST_REF" ]; then
    cp -f "$_host_ref_tmp" "$HOST_REF"
fi

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"; _tr="aarch64-apple-darwin"; _lipo_want="arm64"
        _sys="$BUILD/sysroot-arm64"; _obj="$BUILD/out/arm64-obj"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _ep=""
        _wrap="$BUILD/out/arm64-ccache-wrap"
        _cc="$_wrap/clang-arm64"; _cxx="$_wrap/clang++-arm64"
        _extra_cflags="-Wno-incompatible-sysroot"
    else
        _ta="x86_64"; _tr="x86_64-apple-darwin"; _lipo_want="x86_64"
        _sys="$BUILD/sysroot-amd64"; _obj="$BUILD/out/amd64-obj"
        _sdk="$ROOT/out/amd64-sdk"; _ep="$ROOT/out/amd64-bringup/bin"
        _wrap="$BUILD/out/amd64-ccache-wrap"
        _cc="$_wrap/clang-x86_64"; _cxx="$_wrap/clang++-x86_64"
        _extra_cflags="-mno-avx -mno-avx2 -Wno-incompatible-sysroot"
    fi

    if [ "${FORCE_DEPS:-0}" = "1" ] || [ ! -f "$BUILD/brotli-$_arch/lib/libbrotlienc.a" ] || [ ! -f "$_sys/usr/lib/liblzfse.a" ]; then
        echo "=== [$_arch] Building compression deps (in-tree contrib/lzfse + lz4 + google/brotli) ==="
        bash "$ROOT/tools/build-compression-deps.sh" --arch "$_arch"
    fi

    echo "=== [$_arch] Building & installing /usr/lib/libcompression.dylib + compression.modulemap ==="
    make -C "$ROOT/Libraries/libcompression" ARCH="$_arch" EDEN_SDKROOT="$_sdk" all install

    echo "=== [$_arch] Building & installing Foundation.framework (linked against -lcompression) ==="
    (
        [ -n "$_ep" ] && [ -d "$_ep" ] && export PATH="$_ep:$PATH"
        export PATH="$TC/usr/bin:$PATH"
        export CC="$_cc" CXX="$_cxx"
        export MAKEOBJDIRPREFIX="$_obj" MAKESYSPATH="$ROOT/BSD/share/mk"
        export SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" RAVYN_SDKROOT="$_sdk" TARGET_ARCH="$_ta"
        export ROOT_SOURCE_DIR="$ROOT" MACOS_VERSION_MIN="11.0"
        export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
        unset MACOSX_DEPLOYMENT_TARGET
        bmake -C "$ROOT/Frameworks/Foundation" -j8 \
            CC="$_cc" CXX="$_cxx" \
            TOOLCHAIN="$TC" \
            TARGET_ARCH="$_ta" SYSROOT_DIR="$_sys" EDEN_SDKROOT="$_sdk" \
            RAVYN_SDKROOT="$_sdk" MAKEOBJDIRPREFIX="$_obj" \
            ROOT_SOURCE_DIR="$ROOT" MACOS_VERSION_MIN="11.0" \
            HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
            all install > "$OUT_BASE/foundation-build-$_arch.log" 2>&1 \
            || { tail -n 40 "$OUT_BASE/foundation-build-$_arch.log" >&2; exit 1; }
    )

    echo "=== [$_arch] Binary & symbol export hygiene audit ==="
    _lib="$_sys/usr/lib/libcompression.dylib"
    _fnd="$_sys/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    _mmap="$_sys/usr/include/compression.modulemap"

    if [ ! -f "$_mmap" ]; then
        echo "FAIL [$_arch] missing $_mmap" >&2
        exit 1
    fi

    for pair in \
        "$_lib:/usr/lib/libcompression.dylib" \
        "$_fnd:/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"; do
        _f="${pair%%:*}"
        _want="${pair#*:}"
        if [ ! -f "$_f" ]; then
            echo "FAIL [$_arch] missing binary $_f" >&2
            exit 1
        fi
        _la=$(lipo -archs "$_f")
        if [ "$_la" != "$_lipo_want" ]; then
            echo "FAIL [$_arch] lipo -archs $_f = $_la (want $_lipo_want)" >&2
            exit 1
        fi
        _got=$(otool -D "$_f" | tail -n 1 | tr -d ' \r')
        if [ "$_got" != "$_want" ]; then
            echo "FAIL [$_arch] otool -D $_f = $_got (want $_want)" >&2
            exit 1
        fi
        if otool -L "$_f" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath"; then
            echo "FAIL [$_arch] host/@rpath leak in $_f:" >&2
            otool -L "$_f" >&2
            exit 1
        fi
    done

    if ! otool -L "$_fnd" | grep -q "/usr/lib/libcompression.dylib"; then
        echo "FAIL [$_arch] Foundation.framework does not link /usr/lib/libcompression.dylib" >&2
        otool -L "$_fnd" >&2
        exit 1
    fi

    # Strict export table hygiene on libcompression.dylib: ONLY _compression_* symbols
    _all_exports=$(nm -gU "$_lib" | awk '{print $NF}')
    _non_comp=$(printf '%s\n' "$_all_exports" | grep -v '^_compression_' || true)
    _leaked=$(printf '%s\n' "$_all_exports" | grep -E '^_(LZ4|LZ4F|lzfse|Brotli)' || true)
    _exp_cnt=$(printf '%s\n' "$_all_exports" | grep -c '^_compression_' || true)
    if [ -n "$_non_comp" ] || [ -n "$_leaked" ] || [ "$_exp_cnt" -ne 14 ]; then
        echo "FAIL [$_arch] libcompression.dylib export hygiene failed (count=$_exp_cnt, non_comp=$_non_comp)" >&2
        nm -gU "$_lib" >&2
        exit 1
    fi
    if ! printf '%s\n' "$_all_exports" | grep -qx "_compression_stream_init_with_state_buffer"; then
        echo "FAIL [$_arch] missing _compression_stream_init_with_state_buffer export" >&2
        exit 1
    fi
    echo "OK [$_arch] hygiene PASS: libcompression.dylib ($_exp_cnt _compression_* exports, 0 leaks) + Foundation.framework + compression.modulemap"

    echo "=== [$_arch] Compiling EdenOS probe & UNMODIFIED host macOS Mach-O probe ==="
    mkdir -p "$_sys/usr/local/bin"
    "$TC/usr/bin/clang" -arch "$_ta" --target="$_tr" -O2 -Wall -Wextra \
        -Wno-deprecated-declarations -Wno-missing-method-return-type -Wno-ignored-pragmas \
        $_extra_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$TC/usr/bin/ld64" \
        -isystem "$_sys/usr/include" -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -iframework "$_sys/System/Library/Frameworks" \
        "$PROBE_SRC" -framework Foundation -lcompression -lSystem \
        -o "$_sys/usr/local/bin/HB-P8-ACCEL-4-probe"

    # Unmodified host macOS Mach-O binary compiled against stock Apple macOS SDK!
    /usr/bin/clang -arch "$_ta" -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
        -mmacosx-version-min=11.0 \
        -framework Foundation -lcompression "$PROBE_SRC" \
        -o "$_sys/usr/local/bin/HB-P8-ACCEL-4-host-macho"

    chmod 755 "$_sys/usr/local/bin/HB-P8-ACCEL-4-probe" "$_sys/usr/local/bin/HB-P8-ACCEL-4-host-macho"

    for p in "$_sys/usr/local/bin/HB-P8-ACCEL-4-probe" "$_sys/usr/local/bin/HB-P8-ACCEL-4-host-macho"; do
        _la=$(lipo -archs "$p")
        if [ "$_la" != "$_lipo_want" ]; then
            echo "FAIL [$_arch] lipo -archs $p = $_la (want $_lipo_want)" >&2
            exit 1
        fi
        if otool -L "$p" | tail -n +2 | grep -qE "/usr/local|/opt/homebrew|/Users/|@rpath"; then
            echo "FAIL [$_arch] host/@rpath leak in $p" >&2
            otool -L "$p" >&2
            exit 1
        fi
    done
}

stage_guest_cmds() {
    _root="$1"
    mkdir -p "$_root/usr/local/share/p8-accel4-host-fixtures"
    cp -f "$HOST_FIXTURES"/*.bin "$_root/usr/local/share/p8-accel4-host-fixtures/"
    cat > "$_root/usr/local/share/gate-cmds.sh" << 'GUEST'
#!/bin/sh
set -u
export PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin
FAILS=0

echo "=== P8-ACCEL-4-GUEST: Mode 1 -- EdenOS-compiled probe (self-test + host->guest cross-decode + emit guest blobs) ==="
/usr/local/bin/HB-P8-ACCEL-4-probe --self-test --verify-fixtures /usr/local/share/p8-accel4-host-fixtures --emit-guest-blobs > /tmp/p8-accel4-probe1.out 2>&1
RC1=$?
echo "P8-ACCEL-4-GUEST eden_probe_rc=$RC1"
[ "$RC1" -eq 0 ] || FAILS=$((FAILS + 1))

echo "=== P8-ACCEL-4-GUEST: Mode 2 -- UNMODIFIED HOST-COMPILED MACOS MACH-O probe ==="
/usr/local/bin/HB-P8-ACCEL-4-host-macho --self-test --verify-fixtures /usr/local/share/p8-accel4-host-fixtures
RC2=$?
echo "P8-ACCEL-4-GUEST host_macho_rc=$RC2"
[ "$RC2" -eq 0 ] || FAILS=$((FAILS + 1))

cat /tmp/p8-accel4-probe1.out
grep '^<<' /tmp/p8-accel4-probe1.out
rm -f /tmp/p8-accel4-probe1.out

CORPSES=$(ls /Library/Logs/DiagnosticReports/*.crash /tmp/*.crash 2>/dev/null | wc -l | tr -d ' ')
echo "P8-ACCEL-4-GUEST crash_corpses=$CORPSES"
[ "$CORPSES" = "0" ] || FAILS=$((FAILS + 1))

echo "P8-ACCEL-4-GUEST FAILS=$FAILS"
if [ "$FAILS" -eq 0 ]; then
    echo "GATE-OK"
    exit 0
fi
echo "FAIL: P8-ACCEL-4-GUEST FAILS=$FAILS"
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
        _sys="$BUILD/sysroot-arm64"; _mka="arm64"
    else
        _sys="$BUILD/sysroot-amd64"; _mka="x86_64"
    fi

    acquire_lock
    _stage="$_out/stage-root"
    rm -rf "$_stage"
    cp -cR "$_sys" "$_stage"
    # Remove stale pre-built dyld_shared_cache so dyld loads fresh libcompression & Foundation
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    stage_guest_cmds "$_stage"
    sh "$ROOT/tools/mkimage.sh" --arch "$_mka" --format real --hfs-free-mb 128 \
        --root "$_stage" -o "$_out/gate.img" > "$_out/mkimage.log" 2>&1
    rm -rf "$_stage"
    release_lock

    echo "=== [$_arch] Cold-booting QEMU ==="
    python3 - "$_arch" "$_out" << 'PYEOF'
import os, select, shutil, subprocess, sys, time

arch, out = sys.argv[1], sys.argv[2]
esp, hfs = os.path.join(out, "gate.esp.img"), os.path.join(out, "gate.hfs.img")

def find_tool(name):
    p = shutil.which(name)
    if p:
        return p
    for prefix in ("/opt/homebrew", "/usr/local"):
        cand = os.path.join(prefix, "bin", name)
        if os.path.isfile(cand) and os.access(cand, os.X_OK):
            return cand
    raise RuntimeError(f"Missing required tool: {name}")

def find_edk2(fd_name):
    for prefix in ("/opt/homebrew", "/usr/local", "/usr"):
        cand = os.path.join(prefix, "share", "qemu", fd_name)
        if os.path.isfile(cand):
            return cand
    raise RuntimeError(f"Missing EDK2 firmware: {fd_name}")

if arch == "arm64":
    argv = [
        find_tool("qemu-system-aarch64"), "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", find_edk2("edk2-aarch64-code.fd"),
        "-drive", f"if=none,id=esp,format=raw,file={esp},file.locking=off",
        "-device", "virtio-blk-device,drive=esp", "-device", "virtio-rng-device",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs},file.locking=off",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]
else:
    argv = [
        find_tool("qemu-system-x86_64"), "-M", "q35", "-cpu", "Penryn",
        "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
        "-drive", f"file={esp},format=raw,file.locking=off",
        "-drive", f"file={hfs},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={find_edk2('edk2-x86_64-code.fd')}",
        "-device", "virtio-gpu-pci,xres=1280,yres=800",
    ]

argv += [
    "-nic", "none",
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
            if "GATE-OK" in txt or "FAIL: P8-ACCEL-4-GUEST" in txt or "panic(" in txt:
                break
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill(); p.wait(timeout=5)
        except Exception: pass
    ser.close()
PYEOF

    if grep -aq "panic(" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] kernel panic detected in $_out/serial.log" >&2
        tail -n 40 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi
    if ! grep -aq "GATE-OK" "$_out/serial.log" 2>/dev/null; then
        echo "FAIL [$_arch] missing GATE-OK in $_out/serial.log" >&2
        tail -n 80 "$_out/serial.log" >&2
        cleanup_gate
        exit 1
    fi

    grep -aE "^(=== P8-ACCEL-4-GUEST|PASS |FAIL |SUMMARY |P8-ACCEL-4-GUEST)" "$_out/serial.log" || true

    echo "=== [$_arch] Reverse cross-decode: EdenOS guest blobs -> Host macOS libcompression + Foundation ==="
    _gfix="$_out/guest-fixtures"
    rm -rf "$_gfix"
    mkdir -p "$_gfix"
    python3 - "$_out/serial.log" "$_gfix" << 'PYEOF'
import base64, collections, hashlib, os, re, sys, zlib

log_path, out_dir = sys.argv[1], sys.argv[2]
txt = open(log_path, "r", errors="replace").read().replace("\r\n", "\n").replace("\r", "")

beg_re = re.compile(
    r"<<GUEST_BLOB_BEGIN\s+([A-Za-z0-9_]+)\s+([0-9a-f]{64})\s+([0-9a-f]{64})\s+(\d+)\s+(\d+)>>"
)
end_re = re.compile(
    r"<<GUEST_BLOB_END\s+([A-Za-z0-9_]+)\s+(\d+)\s+(\d+)>>"
)
chunk_re = re.compile(
    r"<<GB64\s+([A-Za-z0-9_]+)\s+(\d+)\s+([A-Za-z0-9+/=]+)\s+([0-9a-f]{8})>>"
)

begins = {}
for m in beg_re.finditer(txt):
    begins[m.group(1)] = (m.group(2), m.group(3), int(m.group(4)), int(m.group(5)))

ends = {}
for m in end_re.finditer(txt):
    ends[m.group(1)] = (int(m.group(2)), int(m.group(3)))

chunks = collections.defaultdict(dict)
for m in chunk_re.finditer(txt):
    name, idx, payload, crc_hex = m.group(1), int(m.group(2)), m.group(3), m.group(4)
    calc_crc = zlib.crc32(payload.encode("ascii")) & 0xFFFFFFFF
    if calc_crc != int(crc_hex, 16):
        sys.stderr.write(
            f"FAIL: blob {name} chunk {idx} CRC32 mismatch: got {calc_crc:08x}, expected {crc_hex}\n"
        )
        sys.exit(1)
    prev = chunks[name].get(idx)
    if prev is not None and prev != payload:
        sys.stderr.write(f"FAIL: blob {name} chunk {idx} conflicting duplicate payload\n")
        sys.exit(1)
    chunks[name][idx] = payload

expected_names = {
    "lzfse_buf", "lzfse_stream",
    "lz4_buf", "lz4_stream",
    "lz4_raw_buf", "lz4_raw_stream",
    "zlib_buf", "zlib_stream",
    "lzma_buf", "lzma_stream",
    "brotli_buf", "brotli_stream",
    "nsdata_lzfse", "nsdata_lz4", "nsdata_lzma", "nsdata_zlib",
}

missing_begins = sorted(expected_names - set(begins.keys()))
if missing_begins:
    sys.stderr.write(f"FAIL: missing GUEST_BLOB_BEGIN for: {', '.join(missing_begins)}\n")
    sys.exit(1)

b64_re = re.compile(r"^[A-Za-z0-9+/=]+$")

def recover_spliced_chunk(text, name, idx, expected_chunk_len):
    prefix_pat = re.compile(rf"<<GB64\s+{re.escape(name)}\s+{idx}\s+")
    for pm in prefix_pat.finditer(text):
        window = text[pm.end():pm.end() + 4096]
        next_tag = window.find("<<")
        if next_tag != -1:
            window = window[:next_tag]
        em = re.search(r"\s+([0-9a-f\n]{8,16})>>", window)
        if not em:
            continue
        crc_hex = re.sub(r"\s+", "", em.group(1))
        if len(crc_hex) != 8:
            continue
        span = window[:em.start()]
        want_crc = int(crc_hex, 16)
        if len(span) < expected_chunk_len:
            continue
        for k in range(expected_chunk_len + 1):
            tail_len = expected_chunk_len - k
            cand = (span[:k] + span[len(span) - tail_len:]) if tail_len > 0 else span[:k]
            if b64_re.match(cand) and (zlib.crc32(cand.encode("ascii")) & 0xFFFFFFFF) == want_crc:
                return cand
    return None

count = 0
recovered_total = 0
for name in sorted(expected_names):
    _raw_sha, blob_sha, exp_len, exp_chunks = begins[name]
    if name not in ends or ends[name] != (exp_len, exp_chunks):
        sys.stderr.write(
            f"FAIL: blob {name} missing or mismatched GUEST_BLOB_END "
            f"(got {ends.get(name)}, expected {(exp_len, exp_chunks)})\n"
        )
        sys.exit(1)
    blob_chunks = chunks.get(name, {})
    b64_total_len = ((exp_len + 2) // 3) * 4
    for i in range(exp_chunks):
        if i not in blob_chunks:
            exp_clen = 76 if i < exp_chunks - 1 else (b64_total_len - 76 * (exp_chunks - 1))
            rec = recover_spliced_chunk(txt, name, i, exp_clen)
            if rec is not None:
                blob_chunks[i] = rec
                recovered_total += 1
    missing_idx = [i for i in range(exp_chunks) if i not in blob_chunks]
    if missing_idx or len(blob_chunks) != exp_chunks:
        sys.stderr.write(
            f"FAIL: blob {name} chunk count/index mismatch: "
            f"got {len(blob_chunks)}/{exp_chunks}, missing={missing_idx[:10]}\n"
        )
        sys.exit(1)
    b64_str = "".join(blob_chunks[i] for i in range(exp_chunks))
    try:
        raw = base64.b64decode(b64_str, validate=True)
    except Exception as exc:
        sys.stderr.write(f"FAIL: blob {name} base64 decode error: {exc}\n")
        sys.exit(1)
    if len(raw) != exp_len:
        sys.stderr.write(f"FAIL: blob {name} length mismatch: got {len(raw)}, expected {exp_len}\n")
        sys.exit(1)
    got_sha = hashlib.sha256(raw).hexdigest()
    if got_sha != blob_sha:
        sys.stderr.write(f"FAIL: blob {name} SHA-256 mismatch: got {got_sha}, expected {blob_sha}\n")
        sys.exit(1)
    with open(os.path.join(out_dir, f"{name}.bin"), "wb") as fp:
        fp.write(raw)
    count += 1

print(f"Extracted {count} guest-compressed blobs from serial log (CRC32 + len + SHA-256 verified)")
if count != 16:
    sys.stderr.write(f"FAIL: expected 16 guest blobs (6 algs x 2 modes + 4 NSData), got {count}\n")
    sys.exit(1)
PYEOF
    "$OUT_BASE/host-probe" --host --verify-fixtures "$_gfix" | tee "$_out/host-verify-guest.log"
    if ! grep -q "SUMMARY HB-P8-ACCEL-4-compression-probe FAILS=0" "$_out/host-verify-guest.log"; then
        echo "FAIL [$_arch] host macOS failed to cross-decode EdenOS guest blobs!" >&2
        cleanup_gate
        exit 1
    fi

    cleanup_gate
    trap - INT TERM EXIT
    echo "=== [$_arch] HB-P8-ACCEL-4-COMPRESSION-GATE PASS ==="
}

if [ "${SKIP_BUILD:-0}" != "1" ]; then
    acquire_lock
    [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && build_arch arm64
    [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && build_arch amd64
    release_lock
fi

[ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ] && run_gate arm64
[ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ] && run_gate amd64
echo "HB-P8-ACCEL-4-COMPRESSION-GATE-ALL-PASS"
