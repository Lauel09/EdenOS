#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-L2-sdk-selfhost-gate.sh: Dual-arch (arm64 + amd64) cold-boot in-guest SDK
# self-hosting gate. Usage: HB-L2-sdk-selfhost-gate.sh [--arch arm64|amd64|both]
set -u
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
. "$ROOT/tools/lib/qemu.sh"
cd "$ROOT" || exit 1

ARCH_ARG="both"; OUT_BASE="${GATE_OUT:-$ROOT/../out/hb-l2-sdk-selfhost}"
TIMEOUT_ARM64="${SELFHOST_TIMEOUT_ARM64:-360}"; TIMEOUT_AMD64="${SELFHOST_TIMEOUT_AMD64:-720}"
while [ $# -gt 0 ]; do
    case "$1" in
    --arch) ARCH_ARG="$2"; shift 2 ;;
    --out)  OUT_BASE="$2"; shift 2 ;;
    *) echo "usage: $0 [--arch arm64|amd64|both] [--out DIR]" >&2; exit 2 ;;
    esac
done
case "$ARCH_ARG" in
    arm64) ARCHES="arm64" ;;
    amd64|x86_64) ARCHES="amd64" ;;
    both) ARCHES="arm64 amd64" ;;
    *) echo "FAIL: unsupported --arch '$ARCH_ARG'" >&2; exit 2 ;;
esac

BUILD="$ROOT/../build"; COORD="$ROOT/../coord"; BL=0; SLOT=""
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
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L2-SDK FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    BL=1; printf 'HB-L2-sdk-selfhost %s %s\n' "$$" "$1" > "$COORD/buildlock/owner"
}

acquire_bootslot() {
    _dl=$(( $(date +%s) + 600 ))
    until [ -n "$SLOT" ]; do
        for n in ${BOOT_SLOTS:-1 2 3}; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
        done
        [ -n "$SLOT" ] && break
        [ "$(date +%s)" -lt "$_dl" ] || { echo "HB-L2-SDK FAIL: no bootslot" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L2-sdk-selfhost %s %s\n' "$$" "$1" > "$COORD/bootslot.$SLOT/owner"
}
release_bootslot() { [ -z "$SLOT" ] || { rm -f "$COORD/bootslot.$SLOT/owner"; rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true; SLOT=""; }; }

stage_guest_probe() {
    _sysroot="$1" _macho_arch="$2"
    mkdir -p "$_sysroot/usr/local/bin"
    cat > "$_sysroot/usr/local/bin/HB-L2-sdk-selfhost-probe.sh" << 'GUEST_EOF'
#!/bin/sh
set -u
export PATH="/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin" HOME=/tmp TMPDIR=/tmp
EXP_ARCH="__EXP_ARCH__"; W=/tmp/hb-l2-sdk; rm -rf "$W"; mkdir -p "$W"; FAILS=0
pass() { echo "SDK-CHECK $1 PASS $2"; }
fail() { echo "SDK-CHECK $1 FAIL $2"; FAILS=$((FAILS + 1)); }
no_leak() { case "$2" in */Users/*|*/opt/homebrew*|*/Applications/Xcode*) fail "leak-$1" "$2"; return 1 ;; esac; return 0; }
clean_log() { grep -v '^objc\[[0-9]*\]: Class OS_os_log is implemented in both' "$1" 2>/dev/null || true; }
check_arch() {
    _fo=$(file "$2" 2>/dev/null); _la=$(lipo -archs "$2" 2>/dev/null)
    printf '%s' "$_fo" | grep -q "$EXP_ARCH" && [ "$_la" = "$EXP_ARCH" ] \
        && pass "arch-$1" "lipo=$_la" || fail "arch-$1" "want=$EXP_ARCH lipo=$_la file=$_fo"
}

DEVDIR=$(xcode-select -p 2>/dev/null); RC=$?
[ "$RC" -eq 0 ] && [ "$DEVDIR" = "/Library/Developer/CommandLineTools" ] && no_leak xcs "$DEVDIR" \
    && pass "xcode-select" "path=$DEVDIR" || fail "xcode-select" "rc=$RC out=$DEVDIR"
SDKPATH=$(xcrun --show-sdk-path 2>/dev/null); RC=$?
[ "$RC" -eq 0 ] && [ "$SDKPATH" = "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk" ] && no_leak sdk "$SDKPATH" \
    && pass "xcrun-sdk" "sdk=$SDKPATH" || fail "xcrun-sdk" "rc=$RC out=$SDKPATH"
[ -f "$SDKPATH/SDKSettings.plist" ] && ! grep -qE '/Users/|/opt/homebrew|/Applications/Xcode' "$SDKPATH/SDKSettings.plist" "$SDKPATH/SDKSettings.json" 2>/dev/null \
    && pass "sdk-plist" "clean=1" || fail "sdk-plist" "missing_or_host_leak"
for tool in clang clang++ ld; do
    TP=$(xcrun --find "$tool" 2>/dev/null); RC=$?
    [ "$RC" -eq 0 ] && [ -x "$TP" ] && no_leak "find-$tool" "$TP" \
        && pass "xcrun-find-$tool" "path=$TP" || fail "xcrun-find-$tool" "rc=$RC out=$TP"
done

cat > "$W/t_c11.c" << 'EOF'
#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/event.h>
#include <unistd.h>
#include <zlib.h>
static void *wr_fn(void *a) { int fd = *(int *)a; char b = 'K'; assert(write(fd, &b, 1) == 1); return NULL; }
int main(void) {
    assert(getpid() > 0); int fds[2]; assert(pipe(fds) == 0); int kq = kqueue(); assert(kq >= 0);
    struct kevent ev, out; EV_SET(&ev, fds[0], EVFILT_READ, EV_ADD | EV_ONESHOT, 0, 0, NULL);
    assert(kevent(kq, &ev, 1, NULL, 0, NULL) == 0);
    pthread_t th; assert(pthread_create(&th, NULL, wr_fn, &fds[1]) == 0);
    struct timespec ts = {5, 0}; int n = kevent(kq, NULL, 0, &out, 1, &ts);
    assert(n == 1 && out.ident == (uintptr_t)fds[0]);
    char c = 0; assert(read(fds[0], &c, 1) == 1 && c == 'K');
    assert(pthread_join(th, NULL) == 0); close(kq); close(fds[0]); close(fds[1]);
    const char *msg = "eden-c11-zlib-roundtrip-payload";
    uLongf clen = compressBound((uLong)strlen(msg)); Bytef cbuf[128], ubuf[128]; uLongf ulen = sizeof(ubuf);
    assert(compress(cbuf, &clen, (const Bytef *)msg, (uLong)strlen(msg)) == Z_OK);
    assert(uncompress(ubuf, &ulen, cbuf, clen) == Z_OK && ulen == strlen(msg) && memcmp(ubuf, msg, ulen) == 0);
    double s = sin(0.7), cs = cos(0.7), id = sqrt(s * s + cs * cs);
    printf("C11-OK kq=%d z=1 math=%d\n", n, (fabs(id - 1.0) < 1e-9) ? 1 : 0); return 0;
}
EOF
if xcrun clang -std=c11 -Wall -Wextra -Werror -O0 "$W/t_c11.c" -lz -lm -o "$W/t_c11" > "$W/c11.log" 2>&1 && [ -z "$(clean_log "$W/c11.log")" ]; then
    check_arch c11 "$W/t_c11"
    O=$("$W/t_c11" 2>/dev/null); RC=$?
    [ "$RC" -eq 0 ] && [ "$O" = "C11-OK kq=1 z=1 math=1" ] && pass "c11" "$O" || fail "c11-run" "rc=$RC out=$O"
else fail "c11-compile" "$(clean_log "$W/c11.log")"; fi

cat > "$W/t_cxx20.cpp" << 'EOF'
#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <typeinfo>
#include <vector>
struct Base { virtual ~Base() = default; virtual int val() const { return 1; } };
struct Derived : Base { int val() const override { return 7; } };
int main() {
    std::vector<int> v{3, 1, 2}; std::sort(v.begin(), v.end());
    std::map<std::string, int> m{{"a", 10}, {"b", 20}};
    int acc = 0; std::mutex mu;
    std::thread t([&] { std::lock_guard<std::mutex> lk(mu); acc = 42; }); t.join();
    int exc = 0;
    try { throw std::runtime_error("eden"); } catch (const std::runtime_error &e) { exc = (std::string(e.what()) == "eden") ? 1 : 0; }
    Base *bp = new Derived(); Derived *dp = dynamic_cast<Derived *>(bp);
    int rtti = (dp != nullptr && dp->val() == 7 && typeid(*bp) == typeid(Derived)) ? 1 : 0; delete bp;
    std::printf("CXX20-OK vec=%zu map=%zu thr=%d exc=%d rtti=%d\n", v.size(), m.size(), acc, exc, rtti);
    return 0;
}
EOF
if xcrun clang++ -std=c++20 -Wall -Wextra -Werror -O0 "$W/t_cxx20.cpp" -o "$W/t_cxx20" > "$W/cxx20.log" 2>&1 && [ -z "$(clean_log "$W/cxx20.log")" ]; then
    check_arch cxx20 "$W/t_cxx20"
    O=$("$W/t_cxx20" 2>/dev/null); RC=$?
    [ "$RC" -eq 0 ] && [ "$O" = "CXX20-OK vec=3 map=2 thr=42 exc=1 rtti=1" ] && pass "cxx20" "$O" || fail "cxx20-run" "rc=$RC out=$O"
else fail "cxx20-compile" "$(clean_log "$W/cxx20.log")"; fi

cat > "$W/t_objc.m" << 'EOF'
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
int main(void) {
    @autoreleasepool {
        NSString *s = [NSString stringWithFormat:@"%s-%s", "eden", "sdk"];
        NSDictionary *d = @{@"name": s, @"ver": @26}; NSError *err = nil;
        NSData *jd = [NSJSONSerialization dataWithJSONObject:d options:0 error:&err];
        if (!jd || err) return 2;
        NSDictionary *rt = [NSJSONSerialization JSONObjectWithData:jd options:0 error:&err];
        if (!rt || err || ![rt[@"name"] isEqualToString:@"eden-sdk"]) return 3;
        CFStringRef cf = CFStringCreateWithCString(kCFAllocatorDefault, "EdenOS", kCFStringEncodingUTF8);
        CFIndex cflen = cf ? CFStringGetLength(cf) : -1; if (cf) CFRelease(cf);
        printf("OBJC-OK str=%s json=%lu cf=%ld\n", [s UTF8String], (unsigned long)[rt count], (long)cflen);
    }
    return 0;
}
EOF
if xcrun clang -fobjc-arc -Wall -Wextra -Werror -O0 "$W/t_objc.m" -framework Foundation -framework CoreFoundation -o "$W/t_objc" > "$W/objc.log" 2>&1 && [ -z "$(clean_log "$W/objc.log")" ]; then
    check_arch objc "$W/t_objc"
    O=$("$W/t_objc" 2>/dev/null); RC=$?
    [ "$RC" -eq 0 ] && [ "$O" = "OBJC-OK str=eden-sdk json=2 cf=6" ] && pass "objc-arc" "$O" || fail "objc-arc-run" "rc=$RC out=$O"
else fail "objc-arc-compile" "$(clean_log "$W/objc.log")"; fi

[ "$FAILS" -eq 0 ] && { echo "HB-L2-SDK-PROBE-PASS arch=$EXP_ARCH fails=0"; exit 0; }
echo "HB-L2-SDK-PROBE-FAIL arch=$EXP_ARCH fails=$FAILS"; exit 1
GUEST_EOF
    sed -i '' "s/__EXP_ARCH__/$_macho_arch/g" "$_sysroot/usr/local/bin/HB-L2-sdk-selfhost-probe.sh"
    chmod 755 "$_sysroot/usr/local/bin/HB-L2-sdk-selfhost-probe.sh"
}

run_arch() {
    _a="$1"
    if [ "$_a" = arm64 ]; then
        _ma=arm64; _sysroot="$BUILD/sysroot-arm64"; _devsdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
        _tout="$TIMEOUT_ARM64"; _bargs="serial=3"; _free=256
    else
        _ma=x86_64; _sysroot="$BUILD/sysroot-amd64"; _devsdk="$ROOT/out/amd64-sdk"
        _tout="$TIMEOUT_AMD64"; _bargs="serial=3"; _free=1280
    fi
    _out="$OUT_BASE/$_a"; mkdir -p "$_out"; _out=$(CDPATH= cd -- "$_out" && pwd -P)
    _esp="$_out/sdk-$_a.esp.img"; _hfs="$_out/sdk-$_a.hfs.img"; _raw="$_out/sdk-$_a.img"

    if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$_esp" ] || [ ! -f "$_hfs" ]; then
        acquire_buildlock "$_a"
        _sdk="$_sysroot/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk"
        if [ "${REFRESH_SDK:-0}" = "1" ] || [ ! -f "$_sdk/SDKSettings.plist" ]; then
            python3 "$ROOT/tools/clt/gen-guest-sdk.py" --sysroot "$_sysroot" --dev-sdk "$_devsdk" \
                --repo "$ROOT" --arch "$_ma" --manifest "$_out/sdk-manifest.json" || return 1
        fi
        stage_guest_probe "$_sysroot" "$_ma"
        sh "$ROOT/tools/mkimage.sh" --arch "$_ma" --format real --root "$_sysroot" --hfs-free-mb "$_free" \
            --boot-args "$_bargs" -o "$_raw" --verify > "$_out/mkimage.log" 2>&1 || {
            echo "HB-L2-SDK[$_a] FAIL: mkimage" >&2; tail -n 15 "$_out/mkimage.log" >&2; return 1
        }
        rm -rf "$COORD/buildlock"; BL=0
    fi

    acquire_bootslot "$_a"
    _ser="$_out/serial.log"; _qlog="$_out/qemu.log"; _done="$_out/driver.done"
    rm -f "$_done"; : > "$_ser"; : > "$_qlog"
    if [ "$_a" = arm64 ]; then
        eden_qemu_select arm64 --firmware
        set -- "$EDEN_QEMU_BIN" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 4G -smp 2 -bios "$EDEN_QEMU_FW" \
            -drive "if=none,id=esp,format=raw,file=$_esp" -device virtio-blk-device,drive=esp \
            -device ahci,id=ahci0 -drive "if=none,id=root,format=raw,snapshot=on,file=$_hfs" -device ide-hd,drive=root,bus=ahci0.0 \
            -device virtio-rng-device -display none -serial stdio -monitor none -no-reboot
    else
        eden_qemu_select amd64 --firmware
        set -- "$EDEN_QEMU_BIN" -M q35 -cpu Penryn -smp 2 -m 4G -accel tcg,thread=multi -device virtio-rng-pci \
            -drive "file=$_esp,format=raw,file.locking=off" -drive "file=$_hfs,format=raw,snapshot=on,file.locking=off" \
            -drive "if=pflash,format=raw,readonly=on,file=$EDEN_QEMU_FW" -display none -monitor none -no-reboot -no-shutdown -serial stdio
    fi
    echo "HB-L2-SDK[$_a]: cold boot (timeout=${_tout}s)"
    python3 -u - "$_ser" "$_qlog" "$_done" "$_tout" "$@" << 'PY' > "$_out/driver.log" 2>&1
import os, re, select, subprocess, sys, time
ser_p, qlog_p, done_p, tout = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
dl = time.monotonic() + tout
sf = open(ser_p, "wb", buffering=0); qf = open(qlog_p, "wb", buffering=0)
p = subprocess.Popen(sys.argv[5:], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=qf, bufsize=0)
os.set_blocking(p.stdout.fileno(), False); buf = bytearray()
def pump():
    while select.select([p.stdout], [], [], 0)[0]:
        ch = p.stdout.read(65536)
        if not ch: break
        buf.extend(ch); sf.write(ch)
def wait_for(pat, max_s, off=0):
    end = min(dl, time.monotonic() + max_s); rx = re.compile(pat, re.MULTILINE)
    panic = re.compile(rb"panic\(|Debugger called|Kernel panic|Sync Exception", re.IGNORECASE)
    while time.monotonic() < end:
        pump(); data = bytes(buf[off:])
        if panic.search(data): return None, data, "panic"
        m = rx.search(data)
        if m: return m, data, "ok"
        if p.poll() is not None: pump(); return None, bytes(buf[off:]), f"exit_{p.returncode}"
        time.sleep(0.15)
    pump(); return None, bytes(buf[off:]), "timeout"
def send_cmd(cmd, pat, max_s):
    pump(); off = len(buf); p.stdin.write((cmd + "\n").encode()); p.stdin.flush()
    m, ch, why = wait_for(pat, max_s, off); return m, ch.decode("utf-8", "replace"), why
verdict, rc = "FAIL unknown", 2
try:
    m, _, why = wait_for(rb"login:", 220, 0)
    if not m: verdict = f"FAIL login_{why}"; raise SystemExit(2)
    time.sleep(1.0); p.stdin.write(b"root\n"); p.stdin.flush(); time.sleep(2.0)
    m, _, why = send_cmd("echo SDK_SHELL_READY", rb"SDK_SHELL_READY", 60)
    if not m: verdict = f"FAIL shell_{why}"; raise SystemExit(2)
    m, out, why = send_cmd("/bin/sh /usr/local/bin/HB-L2-sdk-selfhost-probe.sh; echo SDK_DONE_RC=$?", rb"SDK_DONE_RC=[0-9]+", 600)
    print(out, flush=True)
    if m and "SDK_DONE_RC=0" in out and "HB-L2-SDK-PROBE-PASS" in out: verdict, rc = "PASS", 0
    else: verdict, rc = f"FAIL probe_{why}", 1
finally:
    try: p.terminate(); p.wait(timeout=5)
    except Exception:
        try: p.kill()
        except Exception: pass
    sf.close(); qf.close(); open(done_p, "w").write(verdict + "\n")
sys.exit(rc)
PY
    _drc=$?; release_bootslot

    _rf=0
    check_r() { if grep -a -q -E "$2" "$_ser" 2>/dev/null; then echo "R-CHECK[$_a] $1 PASS"; else echo "R-CHECK[$_a] $1 FAIL"; _rf=$((_rf + 1)); fi; }
    check_r R1 'RAVYNOS-LOADER-OK'
    rm -f "$_out/loader.log"
    if command -v mcopy >/dev/null 2>&1 && mcopy -o -i "$_esp" '::/ravyn/loader.log' "$_out/loader.log" </dev/null >/dev/null 2>&1 && [ -s "$_out/loader.log" ]; then
        echo "R-CHECK[$_a] R2 PASS"
    else echo "R-CHECK[$_a] R2 FAIL"; _rf=$((_rf + 1)); fi
    check_r R3 'RAVYNOS-KERNEL-LOAD'
    check_r R4 'Darwin Kernel Version|kernel_bootstrap:'
    check_r R5 'pe_arm_map_interrupt_controller: found interrupt-controller|Reallocated master cpu data:.*interrupt stack'
    check_r R6 'corecrypto loaded|Starting pthread kext'
    check_r R7 'BSD root:.*|hfs: mounted'
    check_r R8 'launchd\[1\] has started up'
    check_r R9 'login:'
    grep -E 'SDK-CHECK|HB-L2-SDK-PROBE' "$_out/driver.log" || true
    if [ "$_drc" -eq 0 ] && [ "$_rf" -eq 0 ] && grep -q '^PASS$' "$_done" 2>/dev/null; then
        echo "HB-L2-SDK[$_a]: PASS (R1-R9 green, C11/C++20/ObjC-ARC native)"; return 0
    fi
    echo "HB-L2-SDK[$_a]: FAIL (drv_rc=$_drc r_fails=$_rf done=$(cat "$_done" 2>/dev/null || echo none))"; return 1
}

OVERALL=0
for a in $ARCHES; do run_arch "$a" || OVERALL=1; done
[ "$OVERALL" -eq 0 ] && echo "HB-L2-SDK-SELFHOST-GATE: PASS ($ARCH_ARG)" || echo "HB-L2-SDK-SELFHOST-GATE: FAIL ($ARCH_ARG)"
exit "$OVERALL"
