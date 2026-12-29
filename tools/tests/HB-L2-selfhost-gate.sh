#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L2-selfhost-gate.sh: Cold-boot ARM64 native self-hosting gate (HB-L2-guest-sdk-selfhost).
# Verifies R1-R9 boot markers AND native in-guest (zero host cross-compiler):
#   - xcode-select -p, xcrun --show-sdk-path, xcrun --find {clang,clang++,ld,ar}
#   - xcrun ar smoke check
#   - C11 (pthreads + kqueue + libz) via `xcrun clang -std=c11`
#   - C++20 (<thread> + <filesystem> + <ranges> + exceptions) via `xcrun clang++ -std=c++20`
#   - Objective-C ARC (-framework Foundation -framework CoreGraphics -framework Network)
set -u

export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
cd "$ROOT" || exit 1

BUILD="$ROOT/../build"
COORD="$ROOT/../coord"
SYSROOT="${GATE_SYSROOT:-$BUILD/sysroot-arm64}"
OUT="${1:-$ROOT/../out/hb-l2-selfhost}"
TIMEOUT_S="${SELFHOST_TIMEOUT_S:-360}"

mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)

BL=0; SLOT=""
cleanup() {
    [ "$BL" = 0 ] || { rm -rf "$COORD/buildlock"; BL=0; }
    [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }
}
trap cleanup EXIT INT TERM

acquire_buildlock() {
    _dl=$(( $(date +%s) + 600 ))
    until mkdir -p "$COORD" 2>/dev/null && mkdir "$COORD/buildlock" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$COORD/buildlock/owner" 2>/dev/null || true)
        [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null && { rm -rf "$COORD/buildlock"; continue; }
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L2-SELFHOST FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1
    printf 'HB-L2-selfhost %s build\n' "$$" > "$COORD/buildlock/owner"
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2 3}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L2-SELFHOST FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L2-selfhost %s boot\n' "$$" > "$COORD/bootslot.$SLOT/owner"
    echo "HB-L2-selfhost: took bootslot.$SLOT"
}

ESP_IMG="$OUT/selfhost.esp.img"
HFS_IMG="$OUT/selfhost.hfs.img"
RAW_IMG="$OUT/selfhost.img"

if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$ESP_IMG" ] || [ ! -f "$HFS_IMG" ]; then
    acquire_buildlock
    SDK_DIR="$SYSROOT/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk"
    if [ "${REFRESH_SDK:-0}" = "1" ] || [ ! -f "$SDK_DIR/SDKSettings.json" ]; then
        python3 "$ROOT/tools/clt/gen-guest-sdk.py" \
            --sysroot "$SYSROOT" \
            --dev-sdk "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk" \
            --repo "$ROOT" --manifest "$OUT/sdk-manifest.json" || exit 1
    fi

    mkdir -p "$SYSROOT/usr/local/bin"
    cat > "$SYSROOT/usr/local/bin/HB-L2-selfhost-probe.sh" << 'GUEST_PROBE'
#!/bin/sh
set -u
export PATH="/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin" HOME=/tmp TMPDIR=/tmp
W=/tmp/hb-l2-selfhost; rm -rf "$W"; mkdir -p "$W"
FAILS=0
pass() { echo "SELFHOST-CHECK $1 PASS $2"; }
fail() { echo "SELFHOST-CHECK $1 FAIL $2"; FAILS=$((FAILS + 1)); }

DEVDIR=$(xcode-select -p 2>&1); RC=$?
[ "$RC" -eq 0 ] && [ "$DEVDIR" = "/Library/Developer/CommandLineTools" ] \
    && pass "xcode-select" "path=$DEVDIR" || fail "xcode-select" "rc=$RC out=$DEVDIR"

SDKPATH=$(xcrun --show-sdk-path 2>&1); RC=$?
[ "$RC" -eq 0 ] && [ "$SDKPATH" = "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk" ] \
    && pass "xcrun-sdk" "sdk=$SDKPATH" || fail "xcrun-sdk" "rc=$RC out=$SDKPATH"

for tool in clang clang++ ld ar; do
    TP=$(xcrun --find "$tool" 2>&1); RC=$?
    [ "$RC" -eq 0 ] && [ -x "$TP" ] \
        && pass "xcrun-find-$tool" "path=$TP" || fail "xcrun-find-$tool" "rc=$RC out=$TP"
done

cat > "$W/t_c11.c" << 'EOF'
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/event.h>
#include <unistd.h>
#include <zlib.h>
static void *worker(void *arg) { int *v = (int *)arg; *v = (*v) * 6 + 7; return v; }
int main(void) {
    int val = 5; pthread_t th; void *ret = NULL;
    assert(pthread_create(&th, NULL, worker, &val) == 0);
    assert(pthread_join(th, &ret) == 0 && ret == &val && val == 37);
    int kq = kqueue(), pfd[2]; assert(kq >= 0 && pipe(pfd) == 0);
    struct kevent ev, out;
    EV_SET(&ev, pfd[0], EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
    assert(kevent(kq, &ev, 1, NULL, 0, NULL) == 0 && write(pfd[1], "eden", 4) == 4);
    struct timespec ts = { 2, 0 };
    assert(kevent(kq, NULL, 0, &out, 1, &ts) == 1 && out.data == 4);
    close(pfd[0]); close(pfd[1]); close(kq);
    const char *msg = "EdenOS self-hosting zlib compression check 1234567890!";
    uLong slen = (uLong)strlen(msg) + 1, dlen = compressBound(slen), ulen = 256;
    Bytef comp[256], uncomp[256];
    assert(compress2(comp, &dlen, (const Bytef *)msg, slen, Z_BEST_COMPRESSION) == Z_OK);
    assert(uncompress(uncomp, &ulen, comp, dlen) == Z_OK && ulen == slen && strcmp((const char *)uncomp, msg) == 0);
    printf("C11-PASS val=%d zlen=%lu\n", val, (unsigned long)dlen);
    return 0;
}
EOF

if xcrun clang -std=c11 -O2 -c "$W/t_c11.c" -o "$W/t_c11.o" > "$W/ar.log" 2>&1 \
    && xcrun ar rcs "$W/libt_c11.a" "$W/t_c11.o" >> "$W/ar.log" 2>&1 && [ -s "$W/libt_c11.a" ]; then
    pass "xcrun-ar" "archive=$W/libt_c11.a"
else
    fail "xcrun-ar" "$(cat "$W/ar.log")"
fi

if xcrun clang -std=c11 -O2 -pthread "$W/t_c11.c" -lz -o "$W/t_c11" > "$W/c11.log" 2>&1; then
    O=$("$W/t_c11" 2>&1); RC=$?
    [ "$RC" -eq 0 ] && printf '%s\n' "$O" | grep -q '^C11-PASS ' \
        && pass "c11" "compile_rc=0 run_rc=0 $O" || fail "c11-run" "rc=$RC out=$O"
else
    fail "c11-compile" "$(cat "$W/c11.log")"
fi

cat > "$W/t_cpp20.cpp" << 'EOF'
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <ranges>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
namespace fs = std::filesystem;
int main() {
    int sum = 0;
    std::thread t([&]() {
        std::vector<int> nums = {1, 2, 3, 4, 5, 6, 7, 8};
        auto ev = nums | std::views::filter([](int x){ return x % 2 == 0; })
                       | std::views::transform([](int x){ return x * x; });
        for (int v : ev) sum += v;
    });
    t.join(); assert(sum == 120);
    bool caught = false;
    try { throw std::runtime_error("eden-cpp20-exc"); }
    catch (const std::runtime_error &e) { caught = (std::string(e.what()) == "eden-cpp20-exc"); }
    assert(caught);
    fs::path dir = fs::temp_directory_path() / "eden_selfhost_cpp20_test";
    fs::create_directories(dir);
    fs::path f = dir / "probe.txt";
    { std::ofstream ofs(f); ofs << "eden-fs-ok\n"; }
    assert(fs::exists(f) && fs::file_size(f) == 11);
    fs::remove_all(dir);
    std::cout << "CPP20-PASS sum=" << sum << "\n";
    return 0;
}
EOF

if xcrun clang++ -std=c++20 -O2 "$W/t_cpp20.cpp" -o "$W/t_cpp20" > "$W/cpp20.log" 2>&1; then
    O=$("$W/t_cpp20" 2>&1); RC=$?
    [ "$RC" -eq 0 ] && printf '%s\n' "$O" | grep -q '^CPP20-PASS ' \
        && pass "cpp20" "compile_rc=0 run_rc=0 $O" || fail "cpp20-run" "rc=$RC out=$O"
else
    fail "cpp20-compile" "$(cat "$W/cpp20.log")"
fi

cat > "$W/t_objc.m" << 'EOF'
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Network/Network.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    @autoreleasepool {
        NSMutableArray *items = [NSMutableArray arrayWithObjects:@"Eden", @"SelfHost", nil];
        [items addObject:@"ARC"];
        NSString *joined = [items componentsJoinedByString:@"-"];
        assert([joined isEqualToString:@"Eden-SelfHost-ARC"]);
        const size_t w = 16, h = 16; uint8_t px[16 * 16 * 4]; memset(px, 0, sizeof(px));
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); assert(cs != NULL);
        CGContextRef ctx = CGBitmapContextCreate(px, w, h, 8, w * 4, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        assert(ctx != NULL);
        CGContextSetRGBFillColor(ctx, 1.0, 0.5, 0.25, 1.0);
        CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
        CGContextFlush(ctx);
        assert(px[0] >= 250 && px[3] == 255);
        CGContextRelease(ctx); CGColorSpaceRelease(cs);
        nw_endpoint_t ep = nw_endpoint_create_host("edenos.local", "443");
        assert(ep != NULL && nw_endpoint_get_type(ep) == nw_endpoint_type_host);
        assert(strcmp(nw_endpoint_get_hostname(ep), "edenos.local") == 0 && nw_endpoint_get_port(ep) == 443);
        nw_release(ep);
        printf("OBJC-PASS str=%s px=%u,%u,%u,%u\n", [joined UTF8String], px[0], px[1], px[2], px[3]);
    }
    return 0;
}
EOF

if xcrun clang -fobjc-arc -O2 "$W/t_objc.m" -framework Foundation -framework CoreGraphics -framework Network \
    -o "$W/t_objc" > "$W/objc.log" 2>&1; then
    O=$("$W/t_objc" 2>&1); RC=$?
    [ "$RC" -eq 0 ] && printf '%s\n' "$O" | grep -q 'OBJC-PASS ' \
        && pass "objc-arc" "compile_rc=0 run_rc=0 $(printf '%s\n' "$O" | grep 'OBJC-PASS ')" \
        || fail "objc-arc-run" "rc=$RC out=$O"
else
    fail "objc-arc-compile" "$(cat "$W/objc.log")"
fi

[ "$FAILS" -eq 0 ] && { echo "HB-L2-SELFHOST-PROBE-PASS fails=0"; exit 0; }
echo "HB-L2-SELFHOST-PROBE-FAIL fails=$FAILS"; exit 1
GUEST_PROBE
    chmod 755 "$SYSROOT/usr/local/bin/HB-L2-selfhost-probe.sh"

    sh "$ROOT/tools/mkimage.sh" \
        --arch arm64 --format real --root "$SYSROOT" --hfs-free-mb 256 \
        --boot-args "serial=3" -o "$RAW_IMG" --verify > "$OUT/mkimage.log" 2>&1 || {
        echo "HB-L2-SELFHOST FAIL: mkimage failed (see $OUT/mkimage.log)" >&2
        tail -n 30 "$OUT/mkimage.log" >&2; exit 1
    }
    rm -rf "$COORD/buildlock"; BL=0
fi

acquire_bootslot
SERIAL="$OUT/serial.log"; QEMU_LOG="$OUT/qemu.log"; DONE="$OUT/driver.done"
rm -f "$DONE"; : > "$SERIAL"; : > "$QEMU_LOG"

echo "HB-L2-selfhost: booting qemu-system-aarch64 -smp 2 -m 4G (timeout=${TIMEOUT_S}s)"
eden_qemu_select arm64 --firmware
python3 -u - "$SERIAL" "$QEMU_LOG" "$DONE" "$TIMEOUT_S" \
    "$EDEN_QEMU_BIN" -M virt,gic-version=3,highmem=on -accel hvf -cpu host \
    -m 4G -smp 2 -bios "$EDEN_QEMU_FW" \
    -drive "if=none,id=esp,format=raw,file=$ESP_IMG" -device virtio-blk-device,drive=esp \
    -device ahci,id=ahci0 \
    -drive "if=none,id=root,format=raw,file=$HFS_IMG" -device ide-hd,drive=root,bus=ahci0.0 \
    -device virtio-rng-device -display none -serial stdio -monitor none -no-reboot << 'PY' > "$OUT/driver.log" 2>&1
import os, re, select, subprocess, sys, time
serial_path, qemu_log_path, done_path, timeout_s = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
t0 = time.monotonic(); deadline = t0 + timeout_s
def log(m): print(f"[{time.monotonic() - t0:6.1f}s] {m}", flush=True)
ser_fp = open(serial_path, "wb", buffering=0); qerr_fp = open(qemu_log_path, "wb", buffering=0)
proc = subprocess.Popen(sys.argv[5:], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qerr_fp, bufsize=0)
os.set_blocking(proc.stdout.fileno(), False); buf = bytearray()
def pump():
    while select.select([proc.stdout], [], [], 0)[0]:
        ch = proc.stdout.read(65536)
        if not ch: break
        buf.extend(ch); ser_fp.write(ch)
def wait_for(pat, max_s, off=0):
    end = min(deadline, time.monotonic() + max_s)
    rx = re.compile(pat, re.MULTILINE)
    panic = re.compile(rb"panic\(|Debugger called|Kernel panic|Sync Exception", re.IGNORECASE)
    while time.monotonic() < end:
        pump(); data = bytes(buf[off:])
        if panic.search(data): return None, data, "panic"
        m = rx.search(data)
        if m: return m, data, "ok"
        if proc.poll() is not None: pump(); return None, bytes(buf[off:]), f"qemu_exit_{proc.returncode}"
        time.sleep(0.15)
    pump(); return None, bytes(buf[off:]), "timeout"
def send_cmd(cmd, pat, max_s):
    pump(); off = len(buf); proc.stdin.write((cmd + "\n").encode()); proc.stdin.flush()
    m, ch, why = wait_for(pat, max_s, off); return m, ch.decode("utf-8", "replace"), why
verdict, rc = "FAIL unknown", 2
try:
    log("Waiting for login: prompt...")
    m, _, why = wait_for(rb"login:\s*$", 180, 0)
    if not m: verdict = f"FAIL login_{why}"; raise SystemExit(2)
    log("Logging in as root...")
    m, _, why = send_cmd("root", rb"[#$]\s*$", 60)
    if not m: m, _, why = send_cmd("", rb"[#$]\s*$", 20)
    if not m: verdict = f"FAIL shell_{why}"; raise SystemExit(2)
    log("Running HB-L2-selfhost-probe.sh inside guest...")
    m, out, why = send_cmd("/bin/sh /usr/local/bin/HB-L2-selfhost-probe.sh; echo SELFHOST_DONE_RC=$?", rb"SELFHOST_DONE_RC=[0-9]+", 240)
    print(out, flush=True)
    if not m: verdict = f"FAIL probe_{why}"; raise SystemExit(2)
    if "SELFHOST_DONE_RC=0" in out and "HB-L2-SELFHOST-PROBE-PASS" in out: verdict, rc = "PASS", 0
    else: verdict, rc = "FAIL probe_nonzero", 1
finally:
    try: proc.stdin.write(b"sync\n"); proc.stdin.flush(); time.sleep(0.5)
    except Exception: pass
    try: proc.terminate(); proc.wait(timeout=5)
    except Exception:
        try: proc.kill()
        except Exception: pass
    ser_fp.close(); qerr_fp.close(); open(done_path, "w").write(verdict + "\n")
sys.exit(rc)
PY
DRV_RC=$?

R_FAILS=0
check_r() {
    if grep -a -q -E "$2" "$SERIAL" 2>/dev/null; then echo "R-CHECK $1 PASS"
    else echo "R-CHECK $1 FAIL"; R_FAILS=$((R_FAILS + 1)); fi
}
check_r R1 'RAVYNOS-LOADER-OK64'
if command -v mcopy >/dev/null 2>&1 && mcopy -i "$ESP_IMG" '::/ravyn/loader.log' "$OUT/loader.log" >/dev/null 2>&1 && [ -s "$OUT/loader.log" ]; then
    echo "R-CHECK R2 PASS"
else
    echo "R-CHECK R2 FAIL"; R_FAILS=$((R_FAILS + 1))
fi
check_r R3 'RAVYNOS-KERNEL-LOAD64'
check_r R4 'Darwin Kernel Version|kernel_bootstrap:'
check_r R5 'pe_arm_map_interrupt_controller: found interrupt-controller'
check_r R6 'corecrypto loaded|Starting pthread kext'
check_r R7 'BSD root:.*|hfs: mounted'
check_r R8 'launchd\[1\] has started up'
check_r R9 '^login:'

echo "=== driver.log ==="
cat "$OUT/driver.log"

if [ "$DRV_RC" -eq 0 ] && [ "$R_FAILS" -eq 0 ] && [ -f "$DONE" ] && grep -q '^PASS$' "$DONE"; then
    echo "HB-L2-SELFHOST-GATE: PASS (R1-R9 green, C11/C++20/ObjC-ARC native guest self-hosting verified)"
    exit 0
fi
echo "HB-L2-SELFHOST-GATE: FAIL (drv_rc=$DRV_RC r_fails=$R_FAILS done=$(cat "$DONE" 2>/dev/null || echo none))"
exit 2
