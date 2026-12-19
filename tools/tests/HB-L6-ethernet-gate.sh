#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L6-ethernet-gate.sh -- Dual-arch (arm64 + amd64) cold-boot Intel e1000e PCIe Ethernet gate.
#
# Proves on cold QEMU boot with -netdev user,id=net0 -device e1000e,netdev=net0
# (NO virtio-net-pci) for both arm64 and amd64:
#   1. R1-R9 boot rungs green.
#   2. en0 attaches via EdenIntelE1000e (8086:10D3), NOT EdenVirtIONet.
#   3. eden-ipconfigd obtains DHCP 10.0.2.15 on en0.
#   4. DNS resolves example.com and `curl -fsS https://example.com` succeeds over e1000e DMA.
# Usage: tools/tests/HB-L6-ethernet-gate.sh [--arch arm64|amd64|both]
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ARCH="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH="${2:?missing --arch value}"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done
case "$ARCH" in arm64|amd64|both) ;; *) echo "Invalid --arch: $ARCH" >&2; exit 2 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT_ARM64="$BUILD/sysroot-arm64"
BASE_SYSROOT_ARM64="$BUILD/sysroot-arm64-good"
[ -d "$BASE_SYSROOT_ARM64/System/Library/Extensions" ] || BASE_SYSROOT_ARM64="$SYSROOT_ARM64"
SYSROOT_AMD64="$BUILD/sysroot-amd64"
LOCK="$COORD/buildlock"
OUT="${GATE_OUT:-$ROOT/../out/HB-L6-ethernet-gate}"
FW_ARM64="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
FW_AMD64="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
ARM64_TIMEOUT="${ETH_TIMEOUT:-240}"
AMD64_TIMEOUT="${ETH_AMD64_TIMEOUT:-420}"

mkdir -p "$OUT" "$COORD"

LOCKED=0
acquire_lock() {
    local dl=$(( $(date +%s) + 600 ))
    until mkdir "$LOCK" 2>/dev/null; do
        local o; o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$o" ] && ! kill -0 "$o" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
        [ "$(date +%s)" -lt "$dl" ] || { echo "FAIL: buildlock busy" >&2; exit 1; }
        sleep 2
    done
    printf 'HB-L6-ethernet-gate %s %s\n' "$$" "$(date)" > "$LOCK/owner"
    LOCKED=1
}
release_lock() { [ "$LOCKED" = 1 ] && rm -rf "$LOCK"; LOCKED=0; }
trap release_lock EXIT INT TERM

run_arch() {
    local arch="$1"
    local adir="$OUT/$arch"
    mkdir -p "$adir"
    local ser_log="$adir/serial.log"
    local qemu_log="$adir/qemu.err"
    local img="$adir/e1000e.img"
    local stage_root="$adir/root"
    rm -f "$ser_log" "$qemu_log"

    local sysroot want_lipo mkarch fw timeout_s
    if [ "$arch" = "arm64" ]; then
        sysroot="$SYSROOT_ARM64"; want_lipo="arm64"; mkarch="arm64"; fw="$FW_ARM64"; timeout_s="$ARM64_TIMEOUT"
    else
        sysroot="$SYSROOT_AMD64"; want_lipo="x86_64"; mkarch="x86_64"; fw="$FW_AMD64"; timeout_s="$AMD64_TIMEOUT"
    fi

    for k in IONetworkingFamily EdenIntelE1000e EdenRealtek8169; do
        local kb="$sysroot/System/Library/Extensions/$k.kext/Contents/MacOS/$k"
        [ -f "$kb" ] || { echo "FAIL [$arch]: missing $kb" >&2; return 1; }
        local ka; ka=$(lipo -archs "$kb")
        [ "$ka" = "$want_lipo" ] || { echo "FAIL [$arch]: $k arch=$ka (expected $want_lipo)" >&2; return 1; }
    done

    if [ "${SKIP_MKIMAGE:-0}" != "1" ] || [ ! -f "$img" ]; then
        if [ "$arch" = "arm64" ]; then
            acquire_lock
            echo "=== [arm64] Staging isolated root from $BASE_SYSROOT_ARM64 + Ethernet kexts ==="
            rm -rf "$stage_root"
            cp -cR "$BASE_SYSROOT_ARM64" "$stage_root" 2>/dev/null || cp -a "$BASE_SYSROOT_ARM64" "$stage_root"
            for k in IONetworkingFamily EdenIntelE1000e EdenRealtek8169; do
                rm -rf "$stage_root/System/Library/Extensions/$k.kext"
                cp -Rf "$sysroot/System/Library/Extensions/$k.kext" "$stage_root/System/Library/Extensions/"
            done
            rm -rf "$stage_root/System/Library/Extensions/IO80211Family.kext"
            /usr/bin/python3 "$ROOT/tools/image/kcgen.py" \
                --format coalesced \
                --kernel "$stage_root/System/Library/Kernels/kernel" \
                --kext-dir "$stage_root/System/Library/Extensions" \
                --manifest "$stage_root/System/Library/Kernels/kernelcache.manifest.json" \
                --out "$stage_root/System/Library/Kernels/kernelcache" > "$adir/kcgen.log" 2>&1
            echo "=== [arm64] Building real image for HB-L6-ethernet-gate ==="
            sh "$ROOT/tools/mkimage.sh" --arch arm64 --format real --hfs-free-mb 64 \
                --root "$stage_root" -o "$img" > "$adir/mkimage.log" 2>&1
            /usr/bin/python3 - "$img" << 'PYMBR'
import sys
with open(sys.argv[1], "r+b") as f:
    f.seek(446)
    e1, e2 = f.read(16), f.read(16)
    if e1[4] == 0xAF and e2[4] in (0x0B, 0x0C, 0xEF):
        f.seek(446)
        f.write(e2 + e1)
PYMBR
            release_lock
        else
            echo "=== [amd64] Staging isolated root without IO80211Family + DNS/HTTPS probe ==="
            rm -rf "$stage_root"
            cp -cR "$sysroot" "$stage_root" 2>/dev/null || cp -a "$sysroot" "$stage_root"
            rm -rf "$stage_root/System/Library/Extensions/IO80211Family.kext"
            if [ ! -x "$stage_root/usr/bin/curl" ]; then
                local tc="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
                local sdk="$ROOT/out/amd64-sdk"
                cat > "$adir/eth_https_probe.m" << 'PROBEEOF'
#import <Foundation/Foundation.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    @autoreleasepool {
        struct addrinfo hints, *res = NULL;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo("example.com", "443", &hints, &res) != 0 || !res) {
            fprintf(stderr, "DNS_FAIL\n");
            return 1;
        }
        char ip[64] = {0};
        struct sockaddr_in *sin = (struct sockaddr_in *)res->ai_addr;
        inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip));
        freeaddrinfo(res);
        NSURL *url = [NSURL URLWithString:@"https://example.com"];
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block BOOL ok = NO;
        NSURLSessionDataTask *task = [[NSURLSession sharedSession] dataTaskWithURL:url
            completionHandler:^(NSData *data, NSURLResponse *resp, NSError *err) {
                (void)resp;
                if (!err && data && data.length > 0) {
                    NSString *body = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
                    if (body && [body containsString:@"Example Domain"]) ok = YES;
                }
                dispatch_semaphore_signal(sem);
            }];
        [task resume];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(30 * NSEC_PER_SEC)));
        if (!ok) {
            fprintf(stderr, "HTTPS_FAIL\n");
            return 2;
        }
        printf("DNS_IP=%s\n", ip);
        return 0;
    }
}
PROBEEOF
                mkdir -p "$stage_root/usr/local/bin"
                "$tc/clang" --target=x86_64-apple-darwin19 -mmacos-version-min=10.15 \
                    --sysroot="$sdk" -isysroot "$sdk" \
                    -F"$sdk/System/Library/Frameworks" -F"$sysroot/System/Library/Frameworks" \
                    -L"$sysroot/usr/lib" -fobjc-arc -fblocks -O2 \
                    -o "$stage_root/usr/local/bin/HB-L6-eth-https-probe" \
                    "$adir/eth_https_probe.m" -framework Foundation -lobjc -lSystem
                [ "$(lipo -archs "$stage_root/usr/local/bin/HB-L6-eth-https-probe")" = "x86_64" ]
            fi
            sh "$ROOT/tools/mkimage.sh" --arch x86_64 --format real --hfs-free-mb 64 \
                --root "$stage_root" -o "$img" > "$adir/mkimage.log" 2>&1
        fi
    fi

    local esp_img="$adir/e1000e.esp.img"
    local hfs_img="$adir/e1000e.hfs.img"
    local run_hfs="$adir/run.hfs.img"
    rm -f "$run_hfs"
    cp -c "$hfs_img" "$run_hfs" 2>/dev/null || cp "$hfs_img" "$run_hfs"

    local guest_cmd='i=0; while [ $i -lt 45 ]; do ifconfig en0 2>/dev/null | grep -q "inet 10\.0\.2\.15" && break; sleep 1; i=$((i+1)); done; echo "=== IFCONFIG ==="; ifconfig en0; echo "=== DNS+HTTPS ==="; if command -v curl >/dev/null 2>&1; then IP=$(curl -fsS --max-time 30 -o /tmp/example.html -w "%{remote_ip}" https://example.com) && grep -q "Example Domain" /tmp/example.html && printf "DNS_IP=%s\n" "$IP" && printf "%s%s\n" "HB-L6-ETH-" "PASS" || printf "%s%s\n" "HB-L6-ETH-" "FAIL"; else /usr/local/bin/HB-L6-eth-https-probe && printf "%s%s\n" "HB-L6-ETH-" "PASS" || printf "%s%s\n" "HB-L6-ETH-" "FAIL"; fi'

    echo "=== [$arch] Booting cold QEMU with -device e1000e (NO virtio-net-pci) ==="
    /usr/bin/python3 -u - "$arch" "$ser_log" "$qemu_log" "$guest_cmd" "$timeout_s" "$fw" "$esp_img" "$run_hfs" << 'PYEOF'
import os, re, select, subprocess, sys, time

arch, ser_path, qemu_path, cmd, timeout_s, fw, esp_img, hfs_img = sys.argv[1:9]
deadline = time.time() + float(timeout_s)

if arch == "arm64":
    qemu_argv = [
        "qemu-system-aarch64",
        "-M", "virt,gic-version=3,highmem=on",
        "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
        "-bios", fw,
        "-drive", f"if=none,id=esp,format=raw,file={esp_img}",
        "-device", "virtio-blk-device,drive=esp",
        "-device", "ahci,id=ahci0",
        "-drive", f"if=none,id=root,format=raw,file={hfs_img}",
        "-device", "ide-hd,drive=root,bus=ahci0.0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-device", "virtio-rng-device",
        "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot",
    ]
else:
    qemu_argv = [
        "qemu-system-x86_64",
        "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg",
        "-device", "virtio-rng-pci",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-drive", f"file={esp_img},format=raw,file.locking=off",
        "-drive", f"file={hfs_img},format=raw,file.locking=off",
        "-drive", f"if=pflash,format=raw,readonly=on,file={fw}",
        "-snapshot", "-display", "none", "-monitor", "none",
        "-no-reboot", "-no-shutdown", "-serial", "stdio",
    ]

ser_f = open(ser_path, "wb")
err_f = open(qemu_path, "wb")
proc = subprocess.Popen(qemu_argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=err_f)
os.set_blocking(proc.stdout.fileno(), False)
buf = bytearray()

def pump(wait=0.0):
    r, _, _ = select.select([proc.stdout], [], [], wait)
    if r:
        try:
            chunk = os.read(proc.stdout.fileno(), 65536)
            if chunk:
                ser_f.write(chunk)
                ser_f.flush()
                buf.extend(chunk)
                return len(chunk)
        except BlockingIOError:
            pass
    return 0

def send_paced(text):
    for ch in text:
        proc.stdin.write(ch.encode("utf-8"))
        proc.stdin.flush()
        pump(0.0)
        time.sleep(0.025)

def wait_for(pat, start=0):
    while time.time() < deadline:
        pump(0.1)
        data = bytes(buf[start:])
        if re.search(pat, data):
            return len(buf)
        if b"panic(" in data or b"Kernel Panic" in data or b"Kernel panic" in data or b"Debugger called:" in data:
            t_p = time.time() + 2.0
            while time.time() < t_p:
                pump(0.1)
            print(f"[{arch}] SERIAL-FAIL: kernel panic detected", flush=True)
            return -2
        if proc.poll() is not None:
            pump(0.0)
            data = bytes(buf[start:])
            if re.search(pat, data):
                return len(buf)
            print(f"[{arch}] SERIAL-FAIL: QEMU exited early (rc={proc.returncode})", flush=True)
            return -3
    return -1

rc = 0
try:
    pos = wait_for(rb"login:")
    if pos < 0:
        print(f"[{arch}] SERIAL-FAIL: no login prompt (rc={pos})", flush=True)
        rc = 1
    else:
        time.sleep(0.5)
        send_paced("root\n")
        t_end = min(deadline, time.time() + 30.0)
        logged_in = False
        while time.time() < t_end:
            pump(0.1)
            tail = bytes(buf[pos:])
            if b"Password:" in tail:
                send_paced("\n")
                pos = len(buf)
            if re.search(rb"(# |\$ |root@)", tail):
                logged_in = True
                break
        if not logged_in:
            send_paced("echo ETH-SHELL-$((6*7))\n")
            if wait_for(rb"ETH-SHELL-42", pos) < 0:
                print(f"[{arch}] SERIAL-FAIL: shell did not respond", flush=True)
                rc = 1

    if rc == 0:
        time.sleep(0.5)
        cmd_start = len(buf)
        send_paced(cmd + "\n")
        pos = wait_for(rb"HB-L6-ETH-(PASS|FAIL)", cmd_start)
        if pos < 0:
            print(f"[{arch}] SERIAL-FAIL: guest check timed out (rc={pos})", flush=True)
            rc = 1
        elif b"HB-L6-ETH-PASS" not in bytes(buf[cmd_start:]):
            print(f"[{arch}] SERIAL-FAIL: guest reported HB-L6-ETH-FAIL", flush=True)
            rc = 1
        else:
            print(f"[{arch}] SERIAL-OK: guest reported HB-L6-ETH-PASS", flush=True)
            time.sleep(0.5)
finally:
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
    ser_f.close()
    err_f.close()
sys.exit(rc)
PYEOF

    echo "=== [$arch] Verifying serial log assertions & R1-R9 rungs ==="
    local fail=0
    check_re() {
        if grep -aqE "$2" "$ser_log"; then
            echo "  PASS [$arch] $1"
        else
            echo "  FAIL [$arch] $1 (pattern: $2)"
            fail=1
        fi
    }

    if [ "$arch" = "arm64" ]; then
        check_re "R1 loader OK64"        "RAVYNOS-LOADER-OK64"
        check_re "R3 kernel handoff"     "RAVYNOS-KERNEL-LOAD64"
        check_re "R5 GIC/timer"          "pe_arm_map_interrupt_controller"
    else
        check_re "R1-R4 XNU x86_64"      "RELEASE_X86_64|Darwin Kernel Version"
    fi
    check_re "R4 XNU banner"         "Darwin Kernel Version|kernel_bootstrap"
    check_re "R6 kexts loaded"       "corecrypto|Starting pthread|EdenIntelE1000e"
    check_re "R7 root HFS+ mounted"  "hfs: mounted"
    check_re "R8 launchd started"    "launchd\[1\]"
    check_re "R9 login prompt"       "login:"
    check_re "EdenIntelE1000e ready" "EdenIntelE1000e: ready pci=8086:10d3"
    check_re "DHCP 10.0.2.15 on en0" "inet 10\.0\.2\.15"
    check_re "DNS resolved IP"       "DNS_IP=[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+"
    check_re "HTTPS example.com OK"  "HB-L6-ETH-PASS"

    if grep -aqE "EdenVirtIONet: ready|RavynVirtIONet: ready" "$ser_log"; then
        echo "  FAIL [$arch] VirtIO-Net must NOT be attached"
        fail=1
    else
        echo "  PASS [$arch] No VirtIO-Net attached"
    fi
    if grep -aqE "panic\(|Kernel Panic|Kernel panic|Debugger called:" "$ser_log"; then
        echo "  FAIL [$arch] kernel panic detected"
        fail=1
    else
        echo "  PASS [$arch] 0 kernel panics"
    fi
    return "$fail"
}

TOTAL_FAIL=0
if [ "$ARCH" = "arm64" ] || [ "$ARCH" = "both" ]; then
    run_arch arm64 || TOTAL_FAIL=$((TOTAL_FAIL + 1))
fi
if [ "$ARCH" = "amd64" ] || [ "$ARCH" = "both" ]; then
    run_arch amd64 || TOTAL_FAIL=$((TOTAL_FAIL + 1))
fi

if [ "$TOTAL_FAIL" -ne 0 ]; then
    echo "HB-L6-ethernet-gate: FAIL (arch=$ARCH, logs in $OUT)"
    exit 1
fi
echo "HB-L6-ethernet-gate: ALL PASS (arch=$ARCH, logs in $OUT)"
